/*
 * OV01 original TU 14: 0x00a2e4b0..0x00a31340 (64 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov01/battle_init.h"
#include "main/act_1.h"
#include "ov01/calc.h"
#include "debug_entry_data.h"

/*
 * Debug menu entry: page 0, 1 or 2 selects the status, parameter or spec
 * display.
 */
extern void x1_debugBattle(int page);

void x1_debugEntry(int page) {
    x1_debugBattle(page);
}

const char *x1_debugNameGet(int charaId) {
    if (charaId < DEBUG_NAME_COUNT) {
        return nameTbl[charaId];
    }
    return err;
}

const char *x1_debugWpnGet(int wpnId) {
    if (wpnId < DEBUG_WPN_COUNT) {
        return wpnTbl[wpnId];
    }
    return err;
}

extern int printf(const char *format, ...);
extern int *x1_unitCmdPtrGet(BattleUnit *unit);
extern int x1_frameCntGet(void);
extern unsigned char *x1_dataItmGet(int index);
extern int x1_dataTecGet(int tecId);

extern const char x1_debugEntryAPTidParaText[];
extern const char x1_debugEntryAPText[];
extern const char x1_debugEntryAPPosText[];
extern const char x1_debugEntryAPMotText[];
extern const char x1_debugEntryAPTidTgtText[];
extern const char x1_debugEntryALLText[];
extern const char x1_debugEntryJpText[];
extern const char x1_debugEntryAPPosIdText[];
extern const char x1_debugEntryAPERRORText[];

/* Prints one command-trace line for unit, with the format selected by cmd. */
void x1_debugCmdPrint(BattleUnit *unit, int cmd) {
    int *cmdRec;
    int tid;
    BattleUnit *tgt;
    int para;
    unsigned char flag;

    cmdRec = x1_unitCmdPtrGet(unit);
    tid = cmdRec[1];
    tgt = (BattleUnit *)cmdRec[2];
    para = cmdRec[3];
    switch (cmd) {
    case 1:
    case 2:
    case 3:
        printf(x1_debugEntryAPTidParaText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd], tid, para);
        break;
    case 15:
    case 17:
    case 19:
    case 21:
    case 23:
    case 25:
    case 27:
    case 29:
    case 31:
    case 33:
        printf(x1_debugEntryAPText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd]);
        break;
    case 5:
    case 6:
    case 16:
    case 18:
    case 20:
    case 22:
    case 24:
    case 26:
    case 28:
    case 30:
    case 32:
    case 34:
        printf(x1_debugEntryAPPosText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd], tid);
        break;
    case 13:
        printf(x1_debugEntryAPMotText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd], tid);
        break;
    case 4:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 37:
    case 38:
    case 39:
    case 40:
    case 41:
    case 42:
    case 44:
    case 45:
    case 46:
    case 47:
    case 48:
        printf(x1_debugEntryAPText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd]);
        break;
    case 14:
        if (cmdRec[4] == 3) {
            flag = x1_dataItmGet(para)[8];
        } else {
            flag = *(unsigned char *)x1_dataTecGet(tid);
        }
        printf(x1_debugEntryAPTidTgtText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd], tid, x1_unitNoGet(tgt), x1_debugNameGet(x1_calcUPGet(tgt)->charaId),
               (flag & 0x10) ? x1_debugEntryALLText : x1_debugEntryJpText);
        break;
    case 43:
        printf(x1_debugEntryAPPosIdText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
               x1_calcUPGet(unit)->dblActKind, cmdStrTbl[cmd], tid, cmdRec[2]);
        break;
    default:
        do {
            printf(x1_debugEntryAPERRORText, x1_frameCntGet(), x1_unitNoGet(unit), x1_debugNameGet(x1_calcUPGet(unit)->charaId),
                   x1_calcUPGet(unit)->dblActKind, cmdRec[0]);
        } while (0);
        break;
    }
}

#define DEBUG_THINK_REG_VALID 0x8000
#define DEBUG_THINK_REG_TEXT 0x4000
#define DEBUG_THINK_REG_INDEX_MASK 0x3FFF
#define DEBUG_THINK_NUMERIC_LIMIT 16
#define CMD_STR_TBL_REG_NAMES 0x28

/*
 * Returns the printable name of a think register code, or an empty string
 * when the code is not valid.
 */
char *x1_debugThinkRegName(int reg_code) {
    int reg_index;

    reg_index = reg_code & DEBUG_THINK_REG_INDEX_MASK;
    if (reg_code & DEBUG_THINK_REG_VALID) {
        if (reg_code & DEBUG_THINK_REG_TEXT) {
            if (reg_index < DEBUG_THINK_NUMERIC_LIMIT) {
                sprintf(str_0, debugEntryRText, reg_index);
            } else {
                sprintf(str_0, debugEntryRText2, cmdStrTbl[CMD_STR_TBL_REG_NAMES + reg_index]);
            }
        } else {
            if (reg_index < DEBUG_THINK_NUMERIC_LIMIT) {
                sprintf(str_0, debugEntryRText3, reg_index);
            } else {
                sprintf(str_0, debugEntryRText4, cmdStrTbl[CMD_STR_TBL_REG_NAMES + reg_index]);
            }
        }
    } else {
        str_0[0] = '\0';
    }

    return str_0;
}

extern short x1_thinkRegNo(short pc);
extern short x1_thinkRegGet(unsigned short regIndex);
extern short x1_cmdNum(short pc);
static const char *thinkStrTbl[99];
static const char *thinkExpTbl[6];
extern const char x1_debugEntryJpText2[];
extern const char x1_debugEntryHText[];
extern const char x1_debugEntryHText2[];
extern const char x1_debugEntryHText3[];
extern const char x1_debugEntryJpText3[];
extern const char x1_debugEntryJpText4[];
extern const char x1_debugEntryJpText5[];
extern const char x1_debugEntryJpText6[];
extern const char x1_debugEntryJpText7[];
extern const char x1_debugEntryJpText8[];

/* Prints one think command at pc, selected by cmd, with its register and operand values. */
void x1_debugThinkPrint(int cmd, short pc, short jmp) {
    int regCode, a, b, c;
    char *name;

    printf(x1_debugEntryJpText2, pc, thinkStrTbl[cmd]);
    switch (cmd) {
    case 1:
    case 2: printf(x1_debugEntryHText, jmp); break;
    case 4:
        pc += 2;
        regCode = x1_cmdNum(pc);
        pc += 2;
        b = x1_cmdNum(pc);
        c = x1_cmdNum(pc + 2);
        printf(x1_debugEntryHText2, regCode, thinkExpTbl[b], c, jmp);
        break;
    case 5:
    case 6:
        a = x1_cmdNum(pc + 2);
        printf(x1_debugEntryHText3, a, jmp);
        break;
    case 7:
        pc += 2;
        regCode = x1_thinkRegNo(pc);
        a = x1_cmdNum(pc + 2);
        name = x1_debugThinkRegName(regCode);
        printf(x1_debugEntryJpText3, name, a);
        break;
    case 8:
    case 9:
    case 18:
    case 19:
        pc += 2;
        printf(x1_debugEntryJpText4, x1_debugThinkRegName(x1_thinkRegNo(pc)), x1_cmdNum(pc));
        break;
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 20:
        pc += 2;
        regCode = x1_thinkRegNo(pc);
        pc += 2;
        a = x1_cmdNum(pc);
        jmp = x1_cmdNum(pc - 2);
        name = x1_debugThinkRegName(regCode);
        printf(x1_debugEntryJpText5, name, a, jmp);
        break;
    case 21:
        a = x1_cmdNum(pc + 2);
        printf(x1_debugEntryJpText6, a);
        break;
    case 22:
        regCode = x1_thinkRegNo(pc + 2);
        jmp = x1_thinkRegGet(regCode);
        name = x1_debugThinkRegName(regCode);
        printf(x1_debugEntryJpText4, name, jmp);
        break;
    case 23:
    case 24:
        pc += 2;
        regCode = x1_thinkRegNo(pc);
        pc += 2;
        a = x1_cmdNum(pc);
        b = x1_cmdNum(pc + 2);
        jmp = x1_thinkRegGet(regCode);
        name = x1_debugThinkRegName(regCode);
        printf(x1_debugEntryJpText7, name, a, b, jmp);
        break;
    default:
        printf(x1_debugEntryJpText8);
        regCode = 0;
        break;
    }
}

extern int x1_debugStatDisp(void);
extern int x1_debugSpecDisp(void);
extern int x1_debugParaDisp(void);

void x1_debugBattle(int page) {
    if (page == 0) {
        x1_debugStatDisp();
    } else if (page == 1) {
        x1_debugParaDisp();
    } else if (page == 2) {
        x1_debugSpecDisp();
    }
}

extern const char x1_debugEntryUNITSTATText[];
extern const char x1_debugEntrySTText[];
extern const char x1_debugEntryJpText9[];
extern const char x1_debugEntrySTAText[];
extern const char x1_debugEntrySTPText[];
extern const char x1_debugEntrySTTText[];
extern const char x1_debugEntryJpText10[];

/* Prints a status dump for every non-null battle unit. */
int x1_debugStatDisp(void) {
    BattleUnit **units;
    CalcUnitParam *up;
    unsigned char *base;
    unsigned char *p;
    int count;
    int i;
    int j;
    int k;

    count = x1_unitTblGet(2, &units);
    printf(x1_debugEntryUNITSTATText);
    for (i = 0; i < count; i++) {
        if (units[i] != 0) {
            up = x1_calcUPGet(units[i]);
            base = (unsigned char *)up + 0xC;
            printf(debugEntryLVHPEPText, x1_unitNoGet(units[i]), x1_debugNameGet(up->charaId), up->level,
                   (short)up->currentHp, up->maxHp, (short)up->currentEp, up->maxEp);
            printf(x1_debugEntrySTText);
            for (j = 0; j < 8; j++) {
                printf(x1_debugEntryJpText9, up->statActiveMask[j]);
            }
            printf(x1_debugEntryJpText8);
            printf(x1_debugEntrySTAText);
            for (j = 0; j < 8; j++) {
                printf(x1_debugEntryJpText9, up->statAltMask[j]);
            }
            printf(x1_debugEntryJpText8);
            printf(x1_debugEntrySTPText);
            for (j = 0; j < 8; j++) {
                printf(x1_debugEntryJpText9, up->statProtect[j]);
            }
            printf(x1_debugEntryJpText8);
            printf(x1_debugEntrySTTText);
            for (j = 0; j < 8; j++) {
                p = base + j * 16 + 0xC0;
                for (k = 0; k < 16; k++) {
                    if (*p != 0) {
                        printf(x1_debugEntryJpText10, *p);
                    }
                    p++;
                }
            }
            printf(x1_debugEntryJpText8);
        }
    }
    return 1;
}

/* Prints a parameter dump for every non-null battle unit. */
int x1_debugParaDisp(void) {
    BattleUnit **units;
    CalcUnitParam *up;
    int count;
    int i;

    count = x1_unitTblGet(2, &units);
    printf(debugEntryUNITPARAText);
    for (i = 0; i < count; i++) {
        if (units[i] != 0) {
            up = x1_calcUPGet(units[i]);
            printf(debugEntryLVHPEPText, x1_unitNoGet(units[i]), x1_debugNameGet(up->charaId), up->level,
                   (short)up->currentHp, up->maxHp, (short)up->currentEp, up->maxEp);
            printf(debugEntrySTRVITEATKEDEFHITEVAText, up->baseAtk, up->phyDefense, up->magAttack, up->magDefense,
                   (signed char)up->hitStat, (signed char)up->evadeStat);
            printf(debugEntryAGLBCBPMVTYPECRATEText, up->agility, up->bcValue, up->bpGauge, up->moveKindId,
                   up->counterRate);
            printf(debugEntryWEAKSPECINFOOBJSTATText, up->conditions, up->specDef, up->flags, units[i]->work->flags);
            printf(debugEntryWCTAGLPLUSETHERDISWPNATKADJText, up->waitCount, up->waitCountBase, up->turnBias,
                   up->etherDisableFlags, up->wpnAtkAdj);
        }
    }
    return 1;
}

typedef struct DebugSpecSlot {
    short id;
    short spd;
    short pow;
    short agl;
    short use;
    short kill;
} DebugSpecSlot;

extern char *x1_dataPlChaGet(int cid);
extern const char x1_debugEntrySPECPARAText[];
extern const char x1_debugEntryTidSpdPowAglUseKillText[];

/* Prints the special-slot table of every non-null battle unit whose work flags lack 0x40. */
int x1_debugSpecDisp(void) {
    BattleUnit **units;
    CalcUnitParam *up;
    DebugSpecSlot *sp;
    int count;
    int i;
    int j;

    count = x1_unitTblGet(2, &units);
    printf(x1_debugEntrySPECPARAText);
    for (i = 0; i < count; i++) {
        if (units[i] != 0 && !(units[i]->work->flags & 0x40)) {
            up = x1_calcUPGet(units[i]);
            sp = (DebugSpecSlot *)(x1_dataPlChaGet(up->charaId) + 0x48);
            printf(debugEntryLVHPEPText, x1_unitNoGet(units[i]), x1_debugNameGet(up->charaId), up->level,
                   (short)up->currentHp, up->maxHp, (short)up->currentEp, up->maxEp);
            for (j = 0; j < 8; j++) {
                printf(x1_debugEntryTidSpdPowAglUseKillText, j, sp->id, sp->spd, sp->pow, sp->agl, sp->use, sp->kill);
                sp++;
            }
        }
    }
    return 1;
}

int x1_plMutekiGet(void) {
    return plMuteki;
}

int x1_enMutekiGet(void) {
    return enMuteki;
}

int x1_plIchigekiGet(void) {
    return plIchigeki;
}

extern int x1_dataItmBoxInc(int id);

void x1_debugItemSet(void) {
    int pass;
    int item_id;

    for (pass = 0; pass < 10; pass++) {
        for (item_id = 1; item_id < 36; item_id++) {
            x1_dataItmBoxInc(item_id);
        }
    }
}

extern int x1_calcEtherEquipOrg(int charaId, int slot, int etherId);

void x1_debugEtherSet(void) {
    int slot;

    for (slot = 0; slot < 12; slot++) {
        x1_calcEtherEquipOrg(3, slot, slot + 1);
    }
    for (slot = 0; slot < 10; slot++) {
        x1_calcEtherEquipOrg(1, slot, slot + 0x1B);
    }
    for (slot = 0; slot < 10; slot++) {
        x1_calcEtherEquipOrg(2, slot, slot + 0x11);
    }
    for (slot = 0; slot < 12; slot++) {
        x1_calcEtherEquipOrg(6, slot, slot + 0x25);
    }
    for (slot = 0; slot < 10; slot++) {
        x1_calcEtherEquipOrg(7, slot, slot + 0x31);
    }
    for (slot = 0; slot < 8; slot++) {
        x1_calcEtherEquipOrg(5, slot, slot + 0x48);
    }
}

void x1_debugSkillSet(void) {}

extern int x1_calcAgwsEquipOrg(int agwsId, int charaId);
extern int x1_calcAttEquipOrg(int charaId, int slot, int attId);
extern int x1_calcWpnEquipOrg(int charaId, int slot, int wpnId, int variant);

/* Debug menu: forces a fixed test loadout onto DEBUG_EQU_TEST_CHARA. */
#define DEBUG_EQU_TEST_CHARA 0x1A

int x1_debugEquSet(void) {
    x1_calcAgwsEquipOrg(6, DEBUG_EQU_TEST_CHARA);
    x1_calcWpnEquipOrg(DEBUG_EQU_TEST_CHARA, 0, 0x4E, 0x19);
    x1_calcWpnEquipOrg(DEBUG_EQU_TEST_CHARA, 1, 0x4E, 0x21);
    x1_calcAttEquipOrg(DEBUG_EQU_TEST_CHARA, 0, 1);
    return x1_calcAttEquipOrg(DEBUG_EQU_TEST_CHARA, 1, 1);
}

/*
 * plUnitTblGet returns the base of the party roster. configPlayer cycles the
 * player field (+0x00) over 0..0x1F and configPlPos cycles the position
 * field (+0x02) over 1..9. plUnitTblSet writes both fields back for one slot.
 */
typedef struct DebugPartyUnit {
    short player;   /* +0x00 */
    short position; /* +0x02 */
    unsigned char unmodeled_04[4];
} DebugPartyUnit;

extern DebugPartyUnit *x1_plUnitTblGet(void);
extern void x1_plUnitTblSet(int slot, int player, int position);
extern int x1_valLR(int *value, int min, int max, int step);

/*
 * dataUnitOrgGet returns character chrNo's original stat record;
 * calcTotalParaMenu returns a recalculated copy of the same record. The
 * equip screens below index its agws/engine/frame/accessory/attachment/
 * special/ether/skill ids by the character calcXxxEquipOrg is told to refit.
 */
typedef struct UnitOrgData {
    short maxHp;            /* +0x00 */
    short maxEp;            /* +0x02 */
    short str;              /* +0x04 */
    short vit;              /* +0x06 */
    short eatk;             /* +0x08 */
    short edef;             /* +0x0A */
    signed char hit;        /* +0x0C */
    signed char eva;        /* +0x0D */
    signed char agility;    /* +0x0E */
    signed char moveKindId; /* +0x0F */
    short atkRange;         /* +0x10 */
    short defRange;         /* +0x12 */
    signed char level;      /* +0x14 */
    signed char size;       /* +0x15 */
    signed char cRate;      /* +0x16 */
    signed char ecap;       /* +0x17 */
    unsigned short weak;    /* +0x18 */
    unsigned short spec;    /* +0x1A */
    unsigned short flags;   /* +0x1C */
    short weight;           /* +0x1E */
    signed char bRate;      /* +0x20 */
    signed char bNum;       /* +0x21 */
    unsigned char unmodeled_22[0x24 - 0x22];
    unsigned short protect[8]; /* +0x24 */
    short hp;                  /* +0x34 */
    short ep;                  /* +0x36 */
    short charaId;             /* +0x38 */
    unsigned char unmodeled_3a[0x54 - 0x3A];
    short agwsId;                 /* +0x54 */
    short engineId;               /* +0x56 */
    short frameId;                /* +0x58 */
    signed char weaponVariant[3]; /* +0x5A */
    unsigned char unmodeled_5d;
    short weaponId[3];   /* +0x5E */
    short accessory[3];  /* +0x64 */
    short attachment[3]; /* +0x6A */
    unsigned char unmodeled_70[0x76 - 0x70];
    short norm[6];    /* +0x76 */
    short special[6]; /* +0x82 */
    short ether[12];  /* +0x8E */
    short skill[3];   /* +0xA6 */
} UnitOrgData;

extern UnitOrgData *x1_calcTotalParaMenu(int chrNo, int *attack, int *defense);
extern UnitOrgData *x1_dataUnitOrgGet(int chrNo);

extern PadPrefix x1_PadData;
/*
 * Gain record returned by dataGainGet: experience, money, the TP/EP/SP values
 * and the layer, group and item counts.
 */
typedef struct DebugGainRecord {
    int exp;              /* +0x00: "EXP   =%8d" */
    unsigned short money; /* +0x04: "MONEY =%8d" */
    unsigned char tp;     /* +0x06: "TP    =%4d" */
    unsigned char ep;     /* +0x07: "EP    =%4d" */
    unsigned char sp;     /* +0x08: "SP    =%4d" */
    unsigned char unmodeled_09;
    unsigned char layer[3]; /* +0x0A: "LAY =%3d" */
    unsigned char group[3]; /* +0x0D: "GRP =%3d" */
    unsigned char item[3];  /* +0x10: "ITEM =%3d" */
} DebugGainRecord;

typedef struct DebugGrowRecord {
    int exp;            /* +0x00: "EXP      =%8d" */
    int nextExp;        /* +0x04: "NEXT EXP =%8d" */
    short weaponOffset; /* +0x08: "W OFS    =%4d" */
    short weaponCount;  /* +0x0A: "W CNT    =%4d" */
    int tp;             /* +0x0C: "TP       =%4d" */
    int ep;             /* +0x10: "EP       =%4d" */
    int sp;             /* +0x14: "SP       =%4d" */
    short grow[8];      /* +0x18: "GROW PARA=%4d %4d %4d %4d" x2 */
} DebugGrowRecord;

extern void x1_xglFontDebugPrintf(int x, int y, const char *format, ...);
extern void x1_xglSleep(void);
extern void x1_dataThinkLoad(int thinkNo);
extern int x1_cfEncountGet(void);
extern int x1_cfEventGet(void);
extern int x1_mapNoGet(void);
extern int x1_monsSetNoGet(void);
extern int x1_thinkNoGet(void);
extern int x1_plMutekiGet(void);
extern int x1_enMutekiGet(void);
extern int x1_plIchigekiGet(void);
extern int x1_cameraFlagGet(void);
extern void x1_debugItemSet(void);
extern void x1_debugEtherSet(void);
extern void x1_debugSkillSet(void);
extern int x1_debugEquSet(void);
extern UnitOrgData *x1_dataUnitInitGet(int chrNo);
extern short *x1_dataNormInitGet(int chrNo);
extern short *x1_dataEtherInitGet(int chrNo);
extern DebugGainRecord *x1_dataGainGet(int gainId);
extern char *x1_dataPlChaGet(int cid);
extern int x1_valUD(int *value, int min, int max, int step);
static int configPos;
static int equipPos;
static int (*configCmdTbl[21])(int *);
extern int (*equipCmdTbl[])();
static const char *posName[10];
static const char *szName[5];

extern const char x1_debugEntryJpText11[];
extern const char x1_debugEntryBATTLECONFIG20011001Text[];
extern const char x1_debugEntryBATTLESTARTText[];
extern const char x1_debugEntryTHINKText[];
extern const char x1_debugEntryMONSTERSETText[];
extern const char x1_debugEntryMAPText[];
extern const char x1_debugEntryPLAYER1Text[];
extern const char x1_debugEntryPLAYER2Text[];
extern const char x1_debugEntryPLAYER3Text[];
extern const char x1_debugEntryPLAYER1POSText[];
extern const char x1_debugEntryPLAYER2POSText[];
extern const char x1_debugEntryPLAYER3POSText[];
extern const char x1_debugEntryCAMERAFLAGText[];
extern const char x1_debugEntryPLMUTEKIText[];
extern const char x1_debugEntryENMUTEKIText[];
extern const char x1_debugEntryPLICHIGEKIText[];
extern const char x1_debugEntryCFENCOUNTText[];
extern const char x1_debugEntryCFEVENTText[];
extern const char x1_debugEntrySTATText[];
extern const char x1_debugEntryEQUIPText[];
extern const char x1_debugEntryGAINText[];
extern const char x1_debugEntryYADOYAText[];
extern const char x1_debugEntrySTATText2[];
extern const char x1_debugEntryIDText2[];
extern const char x1_debugEntryHPMAXHPText[];
extern const char x1_debugEntryEPMAXEPText[];
extern const char x1_debugEntrySTRVITText[];
extern const char x1_debugEntryEATKEDEFText[];
extern const char x1_debugEntryHITEVAText[];
extern const char x1_debugEntryAGLMVTYPEText[];
extern const char x1_debugEntryAAREADAREAText[];
extern const char x1_debugEntryLVSIZEText[];
extern const char x1_debugEntryCOUNTECAPText[];
extern const char x1_debugEntryWEAKSPECText[];
extern const char x1_debugEntryINFOWEIGHTText[];
extern const char x1_debugEntryBRATEBNUMText[];
extern const char x1_debugEntryNORMText[];
extern const char x1_debugEntryJpText12[];
extern const char x1_debugEntryETHERText[];
extern const char x1_debugEntryJpText13[];
extern const char x1_debugEntryPROTCText[];
extern const char x1_debugEntryJpText14[];
extern const char x1_debugEntryEQUIPText2[];
extern const char x1_debugEntryAGWSText[];
extern const char x1_debugEntryENGINEText[];
extern const char x1_debugEntryFRAMEText[];
extern const char x1_debugEntryWPN0WIDText[];
extern const char x1_debugEntryWPN1WIDText[];
extern const char x1_debugEntryWPN2WIDText[];
extern const char x1_debugEntryATT0Text[];
extern const char x1_debugEntryATT1Text[];
extern const char x1_debugEntryATT2Text[];
extern const char x1_debugEntryACC0Text[];
extern const char x1_debugEntryACC1Text[];
extern const char x1_debugEntryACC2Text[];
extern const char x1_debugEntrySPECText[];
extern const char x1_debugEntryETH0Text[];
extern const char x1_debugEntryETH4Text[];
extern const char x1_debugEntryETH8Text[];
extern const char x1_debugEntrySKILLText[];
extern const char x1_debugEntryGAINText2[];
extern const char x1_debugEntryEXPText[];
extern const char x1_debugEntryMONEYText[];
extern const char x1_debugEntryTPText[];
extern const char x1_debugEntryEPText[];
extern const char x1_debugEntrySPText[];
extern const char x1_debugEntryLAYGRPITEMText[];
extern const char x1_debugEntryEXPText2[];
extern const char x1_debugEntryNEXTEXPText[];
extern const char x1_debugEntryWOFSText[];
extern const char x1_debugEntryWCNTText[];
extern const char x1_debugEntryTPText2[];
extern const char x1_debugEntryEPText2[];
extern const char x1_debugEntrySPText2[];
extern const char x1_debugEntryGROWPARAText[];
extern const char x1_debugEntryJpText15[];

/*
 * Battle configuration debug screen. Page 0 is the settings list and pages 1
 * to 3 show the stat, equipment and gain records. Cross returns from a page to
 * the list; Cross on the list, or Circle on an entry whose command returns 1,
 * leaves the screen.
 */
void x1_debugBattleConfig(void) {
    DebugPartyUnit *party;
    UnitOrgData *rec;
    DebugGainRecord *gain;
    DebugGrowRecord *grow;
    short *norm;
    short *ether;
    int cmdCount;
    int lastCmd;
    int equipCount;
    int cmdResult;
    int hp;
    int row;
    int h = 9;
    int x = 12;
    int w = 9;
    int column;
    int ep;
    int i;
    int y;
    int *pos;

    party = x1_plUnitTblGet();
    for (cmdCount = 0; configCmdTbl[cmdCount] != 0; cmdCount++) {
    }
    mapNo = x1_mapNoGet();
    monsSet = x1_monsSetNoGet();
    cfEncount = x1_cfEncountGet();
    cfEvent = x1_cfEventGet();
    debugThinkNo = x1_thinkNoGet();
    x1_debugItemSet();
    x1_debugEtherSet();
    x1_debugSkillSet();
    x1_debugEquSet();
    lastCmd = cmdCount - 1;
    for (;;) {
        if (configSeq == 0) {
            /* Page 0: settings list. */
            row = 0;
            x = 12;
            x1_valUD(&configPos, 0, lastCmd, 1);
            {
                int cursorY = h * (configPos + 1) + x;
                float word = *(float *)party;

                *(float *)party = word;
                x1_xglFontDebugPrintf(12, cursorY, x1_debugEntryJpText11);
            }
            {
                union {
                    int i;
                    float f;
                } *view = (void *)configCmdTbl;
                float f = view->f;
                view->f = f;
            }
            pos = &configPos;
            cmdResult = configCmdTbl[*pos](pos);
            pos = 0;
            pos = &configPos;
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryBATTLECONFIG20011001Text);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryBATTLESTARTText);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryTHINKText, debugThinkNo);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryMONSTERSETText, monsSet);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryMAPText, mapNo);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLAYER1Text, x1_debugNameGet(party[0].player));
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLAYER2Text, x1_debugNameGet(party[1].player));
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLAYER3Text, x1_debugNameGet(party[2].player));
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLAYER1POSText, posName[party[0].position]);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLAYER2POSText, posName[party[1].position]);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLAYER3POSText, posName[party[2].position]);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryCAMERAFLAGText, x1_cameraFlagGet());
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLMUTEKIText, x1_plMutekiGet());
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryENMUTEKIText, x1_enMutekiGet());
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryPLICHIGEKIText, x1_plIchigekiGet());
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryCFENCOUNTText, cfEncount);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryCFEVENTText, cfEvent);
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntrySTATText, x1_debugNameGet(statId));
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryEQUIPText, x1_debugNameGet(equipId));
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryGAINText, x1_debugNameGet(gainId));
            x1_xglFontDebugPrintf(12, h * row++ + x, x1_debugEntryYADOYAText);
            if (cmdResult == 1 && (x1_PadData.half_2a & PAD_CIRCLE)) {
                goto done;
            }
            pos = 0;
            if (x1_PadData.half_2a & PAD_CROSS) {
                goto done;
            }
        } else if (configSeq == 1) {
            /* Page 1: stat record of the selected character. */
            row = 0;
            x1_valLR(&statId, 1, DEBUG_CHARA_ID_MAX, 1);
            if (statId < 0x21) {
                rec = x1_dataUnitOrgGet(statId);
                hp = rec->hp;
                ep = rec->ep;
                norm = rec->norm;
                ether = rec->ether;
            } else {
                rec = x1_dataUnitInitGet(statId);
                hp = rec->maxHp;
                ep = rec->maxEp;
                norm = x1_dataNormInitGet(statId);
                ether = x1_dataEtherInitGet(statId);
            }
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntrySTATText2);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryIDText2, x1_debugNameGet(statId));
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryHPMAXHPText, hp, rec->maxHp);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEPMAXEPText, ep, rec->maxEp);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntrySTRVITText, rec->str, rec->vit);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEATKEDEFText, rec->eatk, rec->edef);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryHITEVAText, rec->hit, rec->eva);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryAGLMVTYPEText, rec->agility, rec->moveKindId);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryAAREADAREAText, rec->atkRange, rec->defRange);
            {
                const char *sz = szName[rec->size];
                x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryLVSIZEText, rec->level, sz);
            }
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryCOUNTECAPText, rec->cRate, rec->ecap);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryWEAKSPECText, rec->weak, rec->spec);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryINFOWEIGHTText, rec->flags, rec->weight);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryBRATEBNUMText, rec->bRate, rec->bNum);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryNORMText, norm[0], norm[1], norm[2]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryJpText12, norm[3], norm[4], norm[5]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryETHERText, ether[0], ether[1], ether[2], ether[3]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryJpText13, ether[4], ether[5], ether[6], ether[7]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryJpText13, ether[8], ether[9], ether[10], ether[11]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryPROTCText, rec->protect[0], rec->protect[1],
                               rec->protect[2], rec->protect[3]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryJpText14, rec->protect[4], rec->protect[5],
                               rec->protect[6], rec->protect[7]);
            if (x1_PadData.half_2a & PAD_CROSS) {
                configSeq = 0;
            }
        } else if (configSeq == 2) {
            /* Page 2: equipment of the selected character. */
            row = 0;
            for (equipCount = 0; equipCmdTbl[equipCount] != 0; equipCount++) {
            }
            if (x1_valUD(&equipPos, 0, equipCount - 1, 1) == 1) {
                slot = 0;
                equipPosX = 0;
            }
            column = w;
            x1_xglFontDebugPrintf(column * equipPosX + 12, h * (equipPos + 1) + 12, x1_debugEntryJpText11);
            equipCmdTbl[equipPos]();
            rec = x1_dataUnitOrgGet(equipId);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEQUIPText2);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryIDText2, x1_debugNameGet(equipId));
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryAGWSText, x1_debugNameGet(rec->agwsId));
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryENGINEText, rec->engineId);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryFRAMEText, rec->frameId);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryWPN0WIDText, rec->weaponVariant[0],
                               x1_debugWpnGet(rec->weaponId[0]));
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryWPN1WIDText, rec->weaponVariant[1],
                               x1_debugWpnGet(rec->weaponId[1]));
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryWPN2WIDText, rec->weaponVariant[2],
                               x1_debugWpnGet(rec->weaponId[2]));
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryATT0Text, rec->attachment[0]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryATT1Text, rec->attachment[1]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryATT2Text, rec->attachment[2]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryACC0Text, rec->accessory[0]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryACC1Text, rec->accessory[1]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryACC2Text, rec->accessory[2]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntrySPECText, rec->special[0], rec->special[1],
                               rec->special[2], rec->special[3], rec->special[4], rec->special[5]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryETH0Text, rec->ether[0], rec->ether[1], rec->ether[2],
                               rec->ether[3]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryETH4Text, rec->ether[4], rec->ether[5], rec->ether[6],
                               rec->ether[7]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryETH8Text, rec->ether[8], rec->ether[9], rec->ether[10],
                               rec->ether[11]);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntrySKILLText, rec->skill[0], rec->skill[1], rec->skill[2]);
            if (x1_PadData.half_2a & PAD_CROSS) {
                configSeq = 0;
            }
        } else if (configSeq == 3) {
            /* Page 3: gain record for ids from 0x21, grow record for ids below 0x11. */
            x1_valLR(&gainId, 1, DEBUG_CHARA_ID_MAX, 1);
            row = 0;
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryGAINText2);
            x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryIDText2, x1_debugNameGet(gainId));
            if (gainId >= 0x21) {
                gain = x1_dataGainGet(gainId);
                x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEXPText, gain->exp);
                x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryMONEYText, gain->money);
                x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryTPText, gain->tp);
                x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEPText, gain->ep);
                x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntrySPText, gain->sp);
                for (i = 0; i < 3; i++) {
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryLAYGRPITEMText, gain->layer[i], gain->group[i],
                                       gain->item[i]);
                }
            } else {
                if (gainId < 0x11) {
                    grow = (DebugGrowRecord *)x1_dataPlChaGet(gainId);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEXPText2, grow->exp);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryNEXTEXPText, grow->nextExp);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryWOFSText, grow->weaponOffset);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryWCNTText, grow->weaponCount);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryTPText2, grow->tp);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryEPText2, grow->ep);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntrySPText2, grow->sp);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryGROWPARAText, grow->grow[0], grow->grow[1],
                                       grow->grow[2], grow->grow[3]);
                    x1_xglFontDebugPrintf(12, h * row++ + 12, x1_debugEntryJpText15, grow->grow[4], grow->grow[5],
                                       grow->grow[6], grow->grow[7]);
                }
            }
            if (x1_PadData.half_2a & PAD_CROSS) {
                configSeq = 0;
            }
        }
        x1_xglSleep();
    }
done:
    x1_dataThinkLoad(debugThinkNo);
}

int x1_configStart(int *pos) {
    return 1;
}

/* Debug menu: cycles the character assigned to party slot `slot`. */
extern int x1_configPlayer(int slot);

int x1_configPlayer1(int *pos) {
    return x1_configPlayer(0);
}

int x1_configPlayer2(int *pos) {
    return x1_configPlayer(1);
}

int x1_configPlayer3(int *pos) {
    return x1_configPlayer(2);
}

int x1_configPlayer(int slot) {
    DebugPartyUnit *units;
    int player;

    units = x1_plUnitTblGet();
    player = units[slot].player;
    x1_valLR(&player, 0, 31, 1);
    x1_plUnitTblSet(slot, player, units[slot].position);
    return 0;
}

/* Debug menu: cycles the formation position of party slot `slot`. */
extern int x1_configPlPos(int slot);

int x1_configPlPos1(int *pos) {
    return x1_configPlPos(0);
}

int x1_configPlPos2(int *pos) {
    return x1_configPlPos(1);
}

int x1_configPlPos3(int *pos) {
    return x1_configPlPos(2);
}

int x1_configPlPos(int slot) {
    DebugPartyUnit *units;
    int position;

    units = x1_plUnitTblGet();
    position = units[slot].position;
    x1_valLR(&position, 1, 9, 1);
    x1_plUnitTblSet(slot, units[slot].player, position);
    return 0;
}

extern void x1_monsSetNoSet(int monsSetNo);
int x1_configMonsSet(int *pos) {
    x1_valLR(&monsSet, 0, 0x63, 1);
    x1_monsSetNoSet(monsSet);
    return 0;
}

extern void x1_mapNoSet(int mapNo);
int x1_configMap(int *pos) {
    x1_valLR(&mapNo, 0, 0x63, 1);
    x1_mapNoSet(mapNo);
    return 0;
}

extern int x1_cameraFlagGet(void);
extern void x1_cameraFlagSet(int flag);

int x1_configCamera(int *pos) {
    int flag;

    flag = x1_cameraFlagGet();
    x1_valLR(&flag, 0, 1, 1);
    x1_cameraFlagSet(flag);
    return 0;
}

int x1_configStat(int *pos) {
    extern PadPrefix x1_PadData;

    x1_valLR(&statId, 1, DEBUG_CHARA_ID_MAX, 1);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        configSeq = 1;
    }
    return 0;
}

extern PadPrefix x1_PadData;

int x1_configEqu(int *pos) {
    x1_valLR(&equipId, 1, 0x20, 1);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        configSeq = 2;
        equipPosX = 0;
    }
    return 0;
}

int x1_configGain(int *pos) {
    extern PadPrefix x1_PadData;

    x1_valLR(&gainId, 1, DEBUG_CHARA_ID_MAX, 1);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        configSeq = 3;
        equipPosX = 0;
    }
    return 0;
}

int x1_configPlMuteki(int *pos) {
    int flag;

    flag = x1_plMutekiGet();
    x1_valLR(&flag, 0, 1, 1);
    plMuteki = flag;
    return 0;
}

int x1_configEnMuteki(int *pos) {
    int flag;

    flag = x1_enMutekiGet();
    x1_valLR(&flag, 0, 1, 1);
    enMuteki = flag;
    return 0;
}

int x1_configPlIchigeki(int *pos) {
    int flag;

    flag = x1_plIchigekiGet();
    x1_valLR(&flag, 0, 1, 1);
    plIchigeki = flag;
    return 0;
}

extern void x1_cfEncountSet(int cfEncount);
int x1_configCFEncount(int *pos) {
    x1_valLR(&cfEncount, 0, 0xFFFF, 1);
    x1_cfEncountSet(cfEncount);
    return 0;
}

extern void x1_cfEventSet(int cfEvent);
int x1_configCFEvent(int *pos) {
    x1_valLR(&cfEvent, 0, 0xFFFF, 1);
    x1_cfEventSet(cfEvent);
    return 0;
}

extern void x1_thinkNoSet(int thinkNo);
int x1_configThink(int *pos) {
    x1_valLR(&debugThinkNo, 0, 0x63, 1);
    x1_thinkNoSet(debugThinkNo);
    return 0;
}

int x1_configYadoya(int *pos) {
    int chrNo;
    UnitOrgData *total;
    UnitOrgData *rec;

    if (x1_PadData.half_2a & PAD_CIRCLE) {
        for (chrNo = 1; chrNo <= 0x20; chrNo++) {
            total = x1_calcTotalParaMenu(chrNo, 0, 0);
            rec = x1_dataUnitOrgGet(chrNo);
            rec->hp = total->maxHp;
            rec->ep = total->maxEp;
        }
    }
    return 0;
}

/*
 * PadData+0x2C, the button word; the shared PadPrefix leaves it unmodeled,
 * so the selectors read it through this view of the same object. Bits as
 * src/main/game_debug_menu.h.
 */
typedef struct DebugPadView {
    unsigned char unmodeled_00[0x2C];
    unsigned short buttons; /* +0x2C */
} DebugPadView;

/*
 * Debug menu up/down adjuster: steps *value by step, wrapping at both ends.
 * Returns nonzero when *value changed.
 */
int x1_valUD(int *value, int min, int max, int step) {
    int old = *value;
    unsigned short buttons = ((DebugPadView *)&x1_PadData)->buttons;

    if (buttons & PAD_DOWN) {
        *value += step;
        if (*value > max) {
            *value = min;
        }
    } else if (buttons & PAD_UP) {
        *value -= step;
        if (*value < min) {
            *value = max;
        }
    }
    return *value != old;
}

/*
 * Debug menu left/right adjuster: steps *value by step (Left/Right) or by
 * 10 * step (L1/R1), wrapping from past max to min and from below min to max.
 * Returns nonzero when *value changed.
 */
int x1_valLR(int *value, int min, int max, int step) {
    int old = *value;

    if (((DebugPadView *)&x1_PadData)->buttons & PAD_R1) {
        *value += step * 10;
        if (*value > max) {
            *value = min;
        }
    }
    if (((DebugPadView *)&x1_PadData)->buttons & PAD_L1) {
        *value -= step * 10;
        if (*value < min) {
            *value = max;
        }
    }
    if (((DebugPadView *)&x1_PadData)->buttons & PAD_RIGHT) {
        *value += step;
        if (*value > max) {
            *value = min;
        }
    } else if (((DebugPadView *)&x1_PadData)->buttons & PAD_LEFT) {
        *value -= step;
        if (*value < min) {
            *value = max;
        }
    }
    return *value != old;
}

int x1_equipChar(void) {
    x1_valLR(&equipId, 1, 0x20, 1);
    return 0;
}

int x1_equipAgws(void) {
    UnitOrgData *unit;
    int agwsId;

    unit = x1_dataUnitOrgGet(equipId);
    agwsId = unit->agwsId;
    x1_valLR(&agwsId, 0x11, 0x20, 1);
    x1_calcAgwsEquipOrg(unit->charaId, agwsId);
    return 0;
}

extern int x1_calcEngineEquipOrg(int charaId, int engineId);

int x1_equipEngine(void) {
    UnitOrgData *unit;
    int engineId;

    unit = x1_dataUnitOrgGet(equipId);
    engineId = unit->engineId;
    x1_valLR(&engineId, 0, 0x28, 1);
    x1_calcEngineEquipOrg(unit->charaId, engineId);
    return 0;
}

extern int x1_calcFrameEquipOrg(int charaId, int frameId);

int x1_equipFrame(void) {
    UnitOrgData *unit;
    int frameId;

    unit = x1_dataUnitOrgGet(equipId);
    frameId = unit->frameId;
    x1_valLR(&frameId, 0, 0x29, 1);
    x1_calcFrameEquipOrg(unit->charaId, frameId);
    return 0;
}

/* Debug equip menu: cycles the weapon in equipment slot `slot` of the
   character selected by equipId. */
extern int x1_equipWpn(int slot);

int x1_equipWpn0(void) {
    return x1_equipWpn(0);
}

int x1_equipWpn1(void) {
    return x1_equipWpn(1);
}

int x1_equipWpn2(void) {
    return x1_equipWpn(2);
}

int x1_equipWpn(int slot) {
    UnitOrgData *unit;
    int weapon_id;
    int weapon_variant;

    unit = x1_dataUnitOrgGet(equipId);
    weapon_id = unit->weaponId[slot];
    weapon_variant = unit->weaponVariant[slot];
    if (equipPosX == 0) {
        x1_valLR(&weapon_variant, 0x18, 0x27, 1);
    } else {
        x1_valLR(&weapon_id, 0, 0x73, 1);
    }
    x1_calcWpnEquipOrg(unit->charaId, slot, weapon_id, weapon_variant);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        equipPosX = (equipPosX != 0) ? 0 : 9;
    }
    return 0;
}

/* Debug equip menu: cycles the attachment in equipment slot `slot` of the
   character selected by equipId. */
extern int x1_equipAtt(int slot);

int x1_equipAtt0(void) {
    return x1_equipAtt(0);
}

int x1_equipAtt1(void) {
    return x1_equipAtt(1);
}

int x1_equipAtt2(void) {
    return x1_equipAtt(2);
}

int x1_equipAtt(int slot) {
    UnitOrgData *unit;
    int attId;

    unit = x1_dataUnitOrgGet(equipId);
    attId = unit->attachment[slot];
    x1_valLR(&attId, 0, 0xB2, 1);
    x1_calcAttEquipOrg(unit->charaId, slot, attId);
    return 0;
}

/* Debug equip menu: cycles the accessory in equipment slot `slot` of the
   character selected by equipId. */
extern int x1_equipAcc(int slot);

int x1_equipAcc0(void) {
    return x1_equipAcc(0);
}

int x1_equipAcc1(void) {
    return x1_equipAcc(1);
}

int x1_equipAcc2(void) {
    return x1_equipAcc(2);
}

extern int x1_calcAccEquipOrg(int charaId, int slot, int accId);

int x1_equipAcc(int slot) {
    UnitOrgData *unit;
    int accId;

    unit = x1_dataUnitOrgGet(equipId);
    accId = unit->accessory[slot];
    x1_valLR(&accId, 0, 0xB4, 1);
    x1_calcAccEquipOrg(unit->charaId, slot, accId);
    return 0;
}

extern int x1_calcSpecEquipOrg(int charaId, int slot, int specId);
extern int slot;       /* shared debug cursor for the spec/ether/skill equip screens */
extern int specPos[6]; /* screen cursor column per spec slot */

/*
 * Edits the special-action id of the spec slot selected by slot. Circle moves
 * to the next slot.
 */
int x1_equipSpec(void) {
    UnitOrgData *unit;
    int specId;

    unit = x1_dataUnitOrgGet(equipId);
    specId = unit->special[slot];
    x1_valLR(&specId, 0, 0x74, 1);
    x1_calcSpecEquipOrg(unit->charaId, slot, specId);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        slot += 1;
        if (slot >= 6) {
            slot = 0;
        }
        equipPosX = specPos[slot];
    }
    return 0;
}

extern int x1_equipEther(int firstSlot, int lastSlot);

int x1_equipEther0(void) {
    return x1_equipEther(0, 3);
}

int x1_equipEther1(void) {
    return x1_equipEther(4, 7);
}

int x1_equipEther2(void) {
    return x1_equipEther(8, 0xB);
}

extern int etherPos[4]; /* screen cursor column per ether sub-slot */

/*
 * Edits the ether id of the slot selected by slot within firstSlot..lastSlot.
 * Circle moves to the next slot, wrapping back to firstSlot after lastSlot.
 */
int x1_equipEther(int firstSlot, int lastSlot) {
    UnitOrgData *unit;
    int etherId;

    unit = x1_dataUnitOrgGet(equipId);
    etherId = unit->ether[slot + firstSlot];
    x1_valLR(&etherId, 0, 0xB3, 1);
    x1_calcEtherEquipOrg(unit->charaId, slot + firstSlot, etherId);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        slot += 1;
        if ((lastSlot - firstSlot) < slot) {
            slot = 0;
        }
        equipPosX = etherPos[slot];
    }
    return 0;
}

extern int x1_calcSkillEquipOrg(int charaId, int slot, int skillId);
extern int skillPos[3]; /* screen cursor column per skill slot */

/*
 * Edits the skill id of the skill slot selected by slot. Circle moves to the
 * next of the three slots.
 */
int x1_equipSkill(void) {
    UnitOrgData *unit;
    int skillId;

    unit = x1_dataUnitOrgGet(equipId);
    skillId = unit->skill[slot];
    x1_valLR(&skillId, 0, 0x5B, 1);
    x1_calcSkillEquipOrg(unit->charaId, slot, skillId);
    if (x1_PadData.half_2a & PAD_CIRCLE) {
        slot += 1;
        if (slot >= 3) {
            slot = 0;
        }
        equipPosX = skillPos[slot];
    }
    return 0;
}

extern const char x1_debugEntryNEText[8];
extern const char x1_debugEntryGTText[8];
extern const char x1_debugEntryLTText[8];
extern const char x1_debugEntryLEText[8];
extern const char x1_debugEntryGEText[8];
extern const char x1_debugEntryEQText[8];
extern const char x1_debugEntryUNITText[8];
extern const char x1_debugEntryCMDText[8];
extern const char x1_debugEntryIDText[8];
extern const char x1_debugEntryTGTText[8];
extern const char x1_debugEntryUNITATKText[16];
extern const char x1_debugEntryCMDATKText[8];
extern const char x1_debugEntryTIDATKText[8];
extern const char x1_debugEntryPARAATKText[16];
extern const char x1_debugEntryRRTText[8];
extern const char x1_debugEntryPLNUMText[8];
extern const char x1_debugEntryENNUMText[8];
extern const char x1_debugEntryCAMMODEText[16];
extern const char x1_debugEntryCAMSETACT3Text[16];
extern const char x1_debugEntryCAMCENTERLENGTHText[24];
extern const char x1_debugEntryRSUBText[8];
extern const char x1_debugEntryRPOPText[8];
extern const char x1_debugEntryCAMMOVEText[16];
extern const char x1_debugEntryCAMPERSMOVEMODEText[24];
extern const char x1_debugEntryMAPMULSETText[16];
extern const char x1_debugEntryUNITCREATEText[16];
extern const char x1_debugEntryCAMSHAKEText[16];
extern const char x1_debugEntryUNITPARAGETText[16];
extern const char x1_debugEntryCFEVENTGETText[16];
extern const char x1_debugEntryEVENTText[8];
extern const char x1_debugEntryRORText[8];
extern const char x1_debugEntryMSGPOSText[8];
extern const char x1_debugEntryCAMLOCKText[16];
extern const char x1_debugEntryCFENCOUNTGETText[16];
extern const char x1_debugEntryLIGHTDIRText[16];
extern const char x1_debugEntryLIGHTAMBText[16];
extern const char x1_debugEntryCAMREFMODEText[16];
extern const char x1_debugEntryRRRNDText[8];
extern const char x1_debugEntryATKTBLText[8];
extern const char x1_debugEntryWAITMSGText[16];
extern const char x1_debugEntryATKTBLSEARCHText[16];
extern const char x1_debugEntryCAMCOPYText[16];
extern const char x1_debugEntryRPUTText[8];
extern const char x1_debugEntryCAMREFMOVEMODEText[24];
extern const char x1_debugEntryTHINKSETText[16];
extern const char x1_debugEntryONGOSUBText[8];
extern const char x1_debugEntryTHINKSET2Text[16];
extern const char x1_debugEntryMEMDUMPText[8];
extern const char x1_debugEntryWAITEVENTText[16];
extern const char x1_debugEntryCAMUNITHEIGHTText[16];
extern const char x1_debugEntryTHINKNOGETText[16];
extern const char x1_debugEntryATKSETText[8];
extern const char x1_debugEntryCAMPERSText[16];
extern const char x1_debugEntryCAMCAMMOVEMODEText[24];
extern const char x1_debugEntryCAMSETPOSText[16];
extern const char x1_debugEntryCMDPUTONText[16];
extern const char x1_debugEntryRMULText[8];
extern const char x1_debugEntryDEADTIMEText[16];
extern const char x1_debugEntryATKTBLSORTText[16];
extern const char x1_debugEntryGOText[8];
extern const char x1_debugEntryCAMOFFSANGText[16];
extern const char x1_debugEntrySTATSETText[16];
extern const char x1_debugEntryRSETText[8];
extern const char x1_debugEntryCAMBANKMOVEMODEText[24];
extern const char x1_debugEntryLIGHTCOLText[16];
extern const char x1_debugEntryWAITCNTText[16];
extern const char x1_debugEntryRINCText[8];
extern const char x1_debugEntryRETURNText[8];
extern const char x1_debugEntryTHINKCAMEVENTText[16];
extern const char x1_debugEntryCMDPUTOFFText[16];
extern const char x1_debugEntryTECPARAGETText[16];
extern const char x1_debugEntryBOOSTText[8];
extern const char x1_debugEntryRDIVText[8];
extern const char x1_debugEntrySTATGETText[16];
extern const char x1_debugEntryUNITTBLText[8];
extern const char x1_debugEntryWAITCAMMOVEText[16];
extern const char x1_debugEntryCAMMOVESTOPText[16];
extern const char x1_debugEntrySTATRESETText[16];
extern const char x1_debugEntryHPPERGETText[16];
extern const char x1_debugEntryCAMSETACTText[16];
extern const char x1_debugEntryGOSUBText[8];
extern const char x1_debugEntryONGOText[8];
extern const char x1_debugEntryTBLGETText[8];
extern const char x1_debugEntryATKTBLSORTREVText[16];
extern const char x1_debugEntryRMODText[8];
extern const char x1_debugEntrySTATCHKText[8];
extern const char x1_debugEntryUNITPARASETText[16];
extern const char x1_debugEntryTBLSETText[8];
extern const char x1_debugEntryVPADSETText[16];
extern const char x1_debugEntryNULLText[8];
extern const char x1_debugEntryMONSSETNOGETText[16];
extern const char x1_debugEntryRXORText[8];
extern const char x1_debugEntryPRINTText[8];
extern const char x1_debugEntryUNITCHANGEText[16];
extern const char x1_debugEntryRADDText[8];
extern const char x1_debugEntryCAMCAMMODEText[16];
extern const char x1_debugEntryVPADDISABLEText[16];
extern const char x1_debugEntryRNEGText[8];
extern const char x1_debugEntryCAMOFFSPOSText[16];
extern const char x1_debugEntryCAMCOORDGETText[16];
extern const char x1_debugEntryRANDText[8];
extern const char x1_debugEntryEVENTSLOTGETText[16];
extern const char x1_debugEntryBRAText[8];
extern const char x1_debugEntryRDECText[8];
extern const char x1_debugEntryEXITText[8];
extern const char x1_debugEntryCAMPERSMODEText[16];
extern const char x1_debugEntryCAMBANKMODEText[16];
extern const char x1_debugEntryVPADENEBLEText[16];
extern const char x1_debugEntryPARTYSIZEGETText[16];
extern const char x1_debugEntryCAMSETACT2Text[16];
extern const char x1_debugEntryRNOTText[8];
extern const char x1_debugEntryCAMBANKText[16];
extern const char x1_debugEntryMSGText[8];
extern const char x1_debugEntryCAMTBLSETText[16];
extern const char x1_debugEntryLINECHKText[8];
extern const char x1_debugEntryRPUSHText[8];
extern const char x1_debugEntryA3Text[8];
extern const char x1_debugEntryA2Text[8];
extern const char x1_debugEntryP3Text[8];
extern const char x1_debugEntryP1Text[8];
extern const char x1_debugEntryP2Text[8];
extern const char x1_debugEntryA1Text[8];
extern const char x1_debugEntryP5Text[8];
extern const char x1_debugEntryP6Text[8];
extern const char x1_debugEntryP4Text[8];
extern const char x1_debugEntryMText[8];
extern const char x1_debugEntryLLText[8];
extern const char x1_debugEntrySText[8];
extern const char x1_debugEntryLText[8];
extern const char x1_debugEntrySSText[8];
extern int x1_equipEngine(void);
extern int x1_equipWpn1(void);
extern int x1_equipWpn0(void);
extern int x1_equipAgws(void);
extern int x1_equipAcc1(void);
extern int x1_equipEther0(void);
extern int x1_equipWpn2(void);
extern int x1_equipAcc0(void);
extern int x1_equipAtt1(void);
extern int x1_equipChar(void);
extern int x1_equipAtt2(void);
extern int x1_equipSkill(void);
extern int x1_equipAtt0(void);
extern int x1_equipFrame(void);
extern int x1_equipEther1(void);
extern int x1_equipSpec(void);
extern int x1_equipEther2(void);
extern int x1_equipAcc2(void);

static const char *thinkExpTbl[6] = {x1_debugEntryEQText, x1_debugEntryNEText, x1_debugEntryGTText,
                                     x1_debugEntryGEText, x1_debugEntryLTText, x1_debugEntryLEText};

static const char *regName[12] = {x1_debugEntryUNITText,   x1_debugEntryCMDText,     x1_debugEntryIDText,
                                  x1_debugEntryTGTText,    x1_debugEntryUNITATKText, x1_debugEntryCMDATKText,
                                  x1_debugEntryTIDATKText, x1_debugEntryPARAATKText, x1_debugEntryRRTText,
                                  x1_debugEntryPLNUMText,  x1_debugEntryENNUMText,   x1_debugEntryCAMMODEText};

static const char *thinkStrTbl[99] = {x1_debugEntryEXITText,
                                      x1_debugEntryGOText,
                                      x1_debugEntryGOSUBText,
                                      x1_debugEntryRETURNText,
                                      x1_debugEntryBRAText,
                                      x1_debugEntryONGOText,
                                      x1_debugEntryONGOSUBText,
                                      x1_debugEntryRSETText,
                                      x1_debugEntryRINCText,
                                      x1_debugEntryRDECText,
                                      x1_debugEntryRADDText,
                                      x1_debugEntryRSUBText,
                                      x1_debugEntryRMULText,
                                      x1_debugEntryRDIVText,
                                      x1_debugEntryRMODText,
                                      x1_debugEntryRANDText,
                                      x1_debugEntryRORText,
                                      x1_debugEntryRXORText,
                                      x1_debugEntryRNOTText,
                                      x1_debugEntryRNEGText,
                                      x1_debugEntryRRRNDText,
                                      x1_debugEntryRPUSHText,
                                      x1_debugEntryRPOPText,
                                      x1_debugEntryTBLGETText,
                                      x1_debugEntryTBLSETText,
                                      x1_debugEntryRPUTText,
                                      x1_debugEntryPRINTText,
                                      x1_debugEntryMEMDUMPText,
                                      x1_debugEntryCMDPUTONText,
                                      x1_debugEntryCMDPUTOFFText,
                                      x1_debugEntryNULLText,
                                      x1_debugEntryNULLText,
                                      x1_debugEntryMSGPOSText,
                                      x1_debugEntryMSGText,
                                      x1_debugEntryTHINKSETText,
                                      x1_debugEntryTHINKSET2Text,
                                      x1_debugEntryBOOSTText,
                                      x1_debugEntrySTATCHKText,
                                      x1_debugEntryLINECHKText,
                                      x1_debugEntryUNITPARAGETText,
                                      x1_debugEntryUNITPARASETText,
                                      x1_debugEntryUNITTBLText,
                                      x1_debugEntryUNITCREATEText,
                                      x1_debugEntryUNITCHANGEText,
                                      x1_debugEntryATKTBLText,
                                      x1_debugEntryATKSETText,
                                      x1_debugEntryATKTBLSORTText,
                                      x1_debugEntryATKTBLSORTREVText,
                                      x1_debugEntryATKTBLSEARCHText,
                                      x1_debugEntryTECPARAGETText,
                                      x1_debugEntryMONSSETNOGETText,
                                      x1_debugEntryPARTYSIZEGETText,
                                      x1_debugEntryLIGHTAMBText,
                                      x1_debugEntryLIGHTCOLText,
                                      x1_debugEntryLIGHTDIRText,
                                      x1_debugEntryCAMREFMODEText,
                                      x1_debugEntryCAMCAMMODEText,
                                      x1_debugEntryCAMPERSMODEText,
                                      x1_debugEntryCAMBANKMODEText,
                                      x1_debugEntryCAMREFMOVEMODEText,
                                      x1_debugEntryCAMCAMMOVEMODEText,
                                      x1_debugEntryCAMPERSMOVEMODEText,
                                      x1_debugEntryCAMBANKMOVEMODEText,
                                      x1_debugEntryCAMLOCKText,
                                      x1_debugEntryCAMCOPYText,
                                      x1_debugEntryCAMSETPOSText,
                                      x1_debugEntryCAMSETACTText,
                                      x1_debugEntryCAMSETACT2Text,
                                      x1_debugEntryCAMSETACT3Text,
                                      x1_debugEntryCAMOFFSPOSText,
                                      x1_debugEntryCAMOFFSANGText,
                                      x1_debugEntryCAMMOVEText,
                                      x1_debugEntryCAMSHAKEText,
                                      x1_debugEntryCAMCENTERLENGTHText,
                                      x1_debugEntryCAMUNITHEIGHTText,
                                      x1_debugEntryCAMCOORDGETText,
                                      x1_debugEntryCAMBANKText,
                                      x1_debugEntryCAMPERSText,
                                      x1_debugEntryCAMTBLSETText,
                                      x1_debugEntryCAMMOVESTOPText,
                                      x1_debugEntryEVENTText,
                                      x1_debugEntryWAITEVENTText,
                                      x1_debugEntryWAITCNTText,
                                      x1_debugEntryWAITCAMMOVEText,
                                      x1_debugEntryWAITMSGText,
                                      x1_debugEntryVPADENEBLEText,
                                      x1_debugEntryVPADDISABLEText,
                                      x1_debugEntryVPADSETText,
                                      x1_debugEntryMAPMULSETText,
                                      x1_debugEntryHPPERGETText,
                                      x1_debugEntryEVENTSLOTGETText,
                                      x1_debugEntryTHINKCAMEVENTText,
                                      x1_debugEntryCFENCOUNTGETText,
                                      x1_debugEntryCFEVENTGETText,
                                      x1_debugEntryTHINKNOGETText,
                                      x1_debugEntrySTATGETText,
                                      x1_debugEntrySTATSETText,
                                      x1_debugEntrySTATRESETText,
                                      x1_debugEntryDEADTIMEText};

static int configPos = 0;

static int equipPos = 0;

static const char *posName[10] = {x1_debugEntryNULLText, x1_debugEntryP1Text, x1_debugEntryP2Text, x1_debugEntryP3Text,
                                  x1_debugEntryP4Text,   x1_debugEntryP5Text, x1_debugEntryP6Text, x1_debugEntryA1Text,
                                  x1_debugEntryA2Text,   x1_debugEntryA3Text};

static const char *szName[5] = {x1_debugEntrySSText, x1_debugEntrySText, x1_debugEntryMText, x1_debugEntryLText, x1_debugEntryLLText};

static int (*configCmdTbl[21])(int *) = {
    x1_configStart,     x1_configThink,   x1_configMonsSet, x1_configMap,    x1_configPlayer1,  x1_configPlayer2,  x1_configPlayer3,
    x1_configPlPos1,    x1_configPlPos2,  x1_configPlPos3,  x1_configCamera, x1_configPlMuteki, x1_configEnMuteki, x1_configPlIchigeki,
    x1_configCFEncount, x1_configCFEvent, x1_configStat,    x1_configEqu,    x1_configGain,     x1_configYadoya,   0};

static int (*equipCmdTbl[19])() = {x1_equipChar,   x1_equipAgws,   x1_equipEngine, x1_equipFrame, x1_equipWpn0, x1_equipWpn1, x1_equipWpn2,
                                   x1_equipAtt0,   x1_equipAtt1,   x1_equipAtt2,   x1_equipAcc0,  x1_equipAcc1, x1_equipAcc2, x1_equipSpec,
                                   x1_equipEther0, x1_equipEther1, x1_equipEther2, x1_equipSkill, 0};

const char x1_debugEntryLEText[8] = "LE";

const char x1_debugEntryLTText[8] = "LT";

const char x1_debugEntryGEText[8] = "GE";

const char x1_debugEntryGTText[8] = "GT";

const char x1_debugEntryNEText[8] = "NE";

const char x1_debugEntryEQText[8] = "EQ";

const char x1_debugEntryCAMMODEText[16] = "CAM_MODE";

const char x1_debugEntryENNUMText[8] = "EN_NUM";

const char x1_debugEntryPLNUMText[8] = "PL_NUM";

const char x1_debugEntryRRTText[8] = "RRT";

const char x1_debugEntryPARAATKText[16] = "PARA_ATK";

const char x1_debugEntryTIDATKText[8] = "TID_ATK";

const char x1_debugEntryCMDATKText[8] = "CMD_ATK";

const char x1_debugEntryUNITATKText[16] = "UNIT_ATK";

const char x1_debugEntryTGTText[8] = "TGT";

const char x1_debugEntryIDText[8] = "ID";

const char x1_debugEntryCMDText[8] = "CMD";

const char x1_debugEntryUNITText[8] = "UNIT";

const char x1_debugEntryDEADTIMEText[16] = "DEAD_TIME";

const char x1_debugEntrySTATRESETText[16] = "STAT_RESET";

const char x1_debugEntrySTATSETText[16] = "STAT_SET";

const char x1_debugEntrySTATGETText[16] = "STAT_GET";

const char x1_debugEntryTHINKNOGETText[16] = "THINKNO_GET";

const char x1_debugEntryCFEVENTGETText[16] = "CF_EVENT_GET";

const char x1_debugEntryCFENCOUNTGETText[16] = "CF_ENCOUNT_GET";

const char x1_debugEntryTHINKCAMEVENTText[16] = "THINK_CAM_EVENT";

const char x1_debugEntryEVENTSLOTGETText[16] = "EVENT_SLOT_GET";

const char x1_debugEntryHPPERGETText[16] = "HP_PER_GET";

const char x1_debugEntryMAPMULSETText[16] = "MAP_MULSET";

const char x1_debugEntryVPADSETText[16] = "VPAD_SET";

const char x1_debugEntryVPADDISABLEText[16] = "VPAD_DISABLE";

const char x1_debugEntryVPADENEBLEText[16] = "VPAD_ENEBLE";

const char x1_debugEntryWAITMSGText[16] = "WAIT_MSG";

const char x1_debugEntryWAITCAMMOVEText[16] = "WAIT_CAM_MOVE";

const char x1_debugEntryWAITCNTText[16] = "WAIT_CNT";

const char x1_debugEntryWAITEVENTText[16] = "WAIT_EVENT";

const char x1_debugEntryEVENTText[8] = "EVENT";

const char x1_debugEntryCAMMOVESTOPText[16] = "CAM_MOVE_STOP";

const char x1_debugEntryCAMTBLSETText[16] = "CAM_TBL_SET";

const char x1_debugEntryCAMPERSText[16] = "CAM_PERS";

const char x1_debugEntryCAMBANKText[16] = "CAM_BANK";

const char x1_debugEntryCAMCOORDGETText[16] = "CAM_COORD_GET";

const char x1_debugEntryCAMUNITHEIGHTText[16] = "CAM_UNIT_HEIGHT";

const char x1_debugEntryCAMCENTERLENGTHText[24] = "CAM_CENTER_LENGTH";

const char x1_debugEntryCAMSHAKEText[16] = "CAM_SHAKE";

const char x1_debugEntryCAMMOVEText[16] = "CAM_MOVE";

const char x1_debugEntryCAMOFFSANGText[16] = "CAM_OFFS_ANG";

const char x1_debugEntryCAMOFFSPOSText[16] = "CAM_OFFS_POS";

const char x1_debugEntryCAMSETACT3Text[16] = "CAM_SET_ACT3";

const char x1_debugEntryCAMSETACT2Text[16] = "CAM_SET_ACT2";

const char x1_debugEntryCAMSETACTText[16] = "CAM_SET_ACT";

const char x1_debugEntryCAMSETPOSText[16] = "CAM_SET_POS";

const char x1_debugEntryCAMCOPYText[16] = "CAM_COPY";

const char x1_debugEntryCAMLOCKText[16] = "CAM_LOCK";

const char x1_debugEntryCAMBANKMOVEMODEText[24] = "CAM_BANK_MOVE_MODE";

const char x1_debugEntryCAMPERSMOVEMODEText[24] = "CAM_PERS_MOVE_MODE";

const char x1_debugEntryCAMCAMMOVEMODEText[24] = "CAM_CAM_MOVE_MODE";

const char x1_debugEntryCAMREFMOVEMODEText[24] = "CAM_REF_MOVE_MODE";

const char x1_debugEntryCAMBANKMODEText[16] = "CAM_BANK_MODE";

const char x1_debugEntryCAMPERSMODEText[16] = "CAM_PERS_MODE";

const char x1_debugEntryCAMCAMMODEText[16] = "CAM_CAM_MODE";

const char x1_debugEntryCAMREFMODEText[16] = "CAM_REF_MODE";

const char x1_debugEntryLIGHTDIRText[16] = "LIGHT_DIR";

const char x1_debugEntryLIGHTCOLText[16] = "LIGHT_COL";

const char x1_debugEntryLIGHTAMBText[16] = "LIGHT_AMB";

const char x1_debugEntryPARTYSIZEGETText[16] = "PARTYSIZE_GET";

const char x1_debugEntryMONSSETNOGETText[16] = "MONSSETNO_GET";

const char x1_debugEntryTECPARAGETText[16] = "TECPARA_GET";

const char x1_debugEntryATKTBLSEARCHText[16] = "ATKTBL_SEARCH";

const char x1_debugEntryATKTBLSORTREVText[16] = "ATKTBL_SORT_REV";

const char x1_debugEntryATKTBLSORTText[16] = "ATKTBL_SORT";

const char x1_debugEntryATKSETText[8] = "ATKSET";

const char x1_debugEntryATKTBLText[8] = "ATKTBL";

const char x1_debugEntryUNITCHANGEText[16] = "UNIT_CHANGE";

const char x1_debugEntryUNITCREATEText[16] = "UNIT_CREATE";

const char x1_debugEntryUNITTBLText[8] = "UNITTBL";

const char x1_debugEntryUNITPARASETText[16] = "UNITPARA_SET";

const char x1_debugEntryUNITPARAGETText[16] = "UNITPARA_GET";

const char x1_debugEntryLINECHKText[8] = "LINECHK";

const char x1_debugEntrySTATCHKText[8] = "STATCHK";

const char x1_debugEntryBOOSTText[8] = "BOOST";

const char x1_debugEntryTHINKSET2Text[16] = "THINKSET2";

const char x1_debugEntryTHINKSETText[16] = "THINKSET";

const char x1_debugEntryMSGText[8] = "MSG";

const char x1_debugEntryMSGPOSText[8] = "MSGPOS";

const char x1_debugEntryNULLText[8] = "NULL";

const char x1_debugEntryCMDPUTOFFText[16] = "CMDPUTOFF";

const char x1_debugEntryCMDPUTONText[16] = "CMDPUTON";

const char x1_debugEntryMEMDUMPText[8] = "MEMDUMP";

const char x1_debugEntryPRINTText[8] = "PRINT";

const char x1_debugEntryRPUTText[8] = "RPUT";

const char x1_debugEntryTBLSETText[8] = "TBLSET";

const char x1_debugEntryTBLGETText[8] = "TBLGET";

const char x1_debugEntryRPOPText[8] = "RPOP";

const char x1_debugEntryRPUSHText[8] = "RPUSH";

const char x1_debugEntryRRRNDText[8] = "RRRND";

const char x1_debugEntryRNEGText[8] = "R_NEG";

const char x1_debugEntryRNOTText[8] = "R_NOT";

const char x1_debugEntryRXORText[8] = "R_XOR";

const char x1_debugEntryRORText[8] = "R_OR";

const char x1_debugEntryRANDText[8] = "R_AND";

const char x1_debugEntryRMODText[8] = "RMOD";

const char x1_debugEntryRDIVText[8] = "RDIV";

const char x1_debugEntryRMULText[8] = "RMUL";

const char x1_debugEntryRSUBText[8] = "RSUB";

const char x1_debugEntryRADDText[8] = "RADD";

const char x1_debugEntryRDECText[8] = "RDEC";

const char x1_debugEntryRINCText[8] = "RINC";

const char x1_debugEntryRSETText[8] = "RSET";

const char x1_debugEntryONGOSUBText[8] = "ONGOSUB";

const char x1_debugEntryONGOText[8] = "ONGO";

const char x1_debugEntryBRAText[8] = "BRA";

const char x1_debugEntryRETURNText[8] = "RETURN";

const char x1_debugEntryGOSUBText[8] = "GOSUB";

const char x1_debugEntryGOText[8] = "GO";

const char x1_debugEntryEXITText[8] = "EXIT";

const char x1_debugEntryAPTidParaText[40] = "%6d: %1d)%s AP=%2d %s tid=%d para=%d\n";

const char x1_debugEntryAPText[24] = "%6d: %1d)%s AP=%2d %s\n";

const char x1_debugEntryAPPosText[32] = "%6d: %1d)%s AP=%2d %s pos=%d\n";

const char x1_debugEntryAPMotText[32] = "%6d: %1d)%s AP=%2d %s mot=%d\n";

const char x1_debugEntryAPTidTgtText[48] = "%6d: %1d)%s AP=%2d %s tid=%d tgt=%1d)%s %s\n";

const char x1_debugEntryALLText[8] = "ALL";

const char x1_debugEntryJpText[8] = "";

const char x1_debugEntryAPPosIdText[40] = "%6d: %1d)%s AP=%2d %s pos=%d id=%d\n";

const char x1_debugEntryAPERRORText[40] = "%6d: %1d)%s AP=%2d ERROR=%d\n";

const char x1_debugEntryJpText2[16] = "%04X: %s ";

const char x1_debugEntryHText[8] = "%Xh\n";

const char x1_debugEntryHText2[24] = "%d %s %d -> %Xh\n";

const char x1_debugEntryHText3[8] = "%d %Xh\n";

const char x1_debugEntryJpText3[8] = "%s %d\n";

const char x1_debugEntryJpText4[16] = "%s -> %d\n";

const char x1_debugEntryJpText5[16] = "%s %d -> %d\n";

const char x1_debugEntryJpText6[8] = "%d\n";

const char x1_debugEntryJpText7[16] = "%s %d %d -> %d\n";

const char x1_debugEntryJpText8[8] = "\n";

const char x1_debugEntryUNITSTATText[24] = "** UNIT STAT **\n";

const char x1_debugEntrySTText[8] = " ST  ";

const char x1_debugEntryJpText9[8] = "%04X ";

const char x1_debugEntrySTAText[8] = " STA ";

const char x1_debugEntrySTPText[8] = " STP ";

const char x1_debugEntrySTTText[8] = " STT ";

const char x1_debugEntryJpText10[8] = "%d ";

const char x1_debugEntrySPECPARAText[24] = "** SPEC PARA **\n";

const char x1_debugEntryTidSpdPowAglUseKillText[56] = "%1d: tid=%3d spd=%d pow=%d agl=%d use=%d kill=%d\n";

const char x1_debugEntryA3Text[8] = "A3";

const char x1_debugEntryA2Text[8] = "A2";

const char x1_debugEntryA1Text[8] = "A1";

const char x1_debugEntryP6Text[8] = "P6";

const char x1_debugEntryP5Text[8] = "P5";

const char x1_debugEntryP4Text[8] = "P4";

const char x1_debugEntryP3Text[8] = "P3";

const char x1_debugEntryP2Text[8] = "P2";

const char x1_debugEntryP1Text[8] = "P1";

const char x1_debugEntryLLText[8] = "LL";

const char x1_debugEntryLText[8] = "L";

const char x1_debugEntryMText[8] = "M";

const char x1_debugEntrySText[8] = "S";

const char x1_debugEntrySSText[8] = "SS";

const char x1_debugEntryJpText11[8] = ">";

const char x1_debugEntryBATTLECONFIG20011001Text[32] = "\013 --BATTLE CONFIG 2001/10/01--";

const char x1_debugEntryBATTLESTARTText[24] = "\014\200\000\000 BATTLE START";

const char x1_debugEntryTHINKText[16] = "\013 THINK= %2d";

const char x1_debugEntryMONSTERSETText[24] = "\013 MONSTER SET= %2d";

const char x1_debugEntryMAPText[16] = "\013 MAP= %2d";

const char x1_debugEntryPLAYER1Text[16] = "\013 PLAYER1= %s";

const char x1_debugEntryPLAYER2Text[16] = "\013 PLAYER2= %s";

const char x1_debugEntryPLAYER3Text[16] = "\013 PLAYER3= %s";

const char x1_debugEntryPLAYER1POSText[24] = "\013 PLAYER1 POS= %s";

const char x1_debugEntryPLAYER2POSText[24] = "\013 PLAYER2 POS= %s";

const char x1_debugEntryPLAYER3POSText[24] = "\013 PLAYER3 POS= %s";

const char x1_debugEntryCAMERAFLAGText[24] = "\013 CAMERA FLAG= %1d";

const char x1_debugEntryPLMUTEKIText[24] = "\013 PL MUTEKI= %1d";

const char x1_debugEntryENMUTEKIText[24] = "\013 EN MUTEKI= %1d";

const char x1_debugEntryPLICHIGEKIText[24] = "\013 PL ICHIGEKI= %1d";

const char x1_debugEntryCFENCOUNTText[24] = "\013 CF ENCOUNT= %4x";

const char x1_debugEntryCFEVENTText[16] = "\013 CF EVENT= %4x";

const char x1_debugEntrySTATText[16] = "\014\200\000\000 STAT = %s";

const char x1_debugEntryEQUIPText[16] = "\014\200\000\000 EQUIP= %s";

const char x1_debugEntryGAINText[16] = "\014\200\000\000 GAIN = %s";

const char x1_debugEntryYADOYAText[16] = "\014\200\000\000 YADOYA";

const char x1_debugEntrySTATText2[16] = "\013 --STAT--";

const char x1_debugEntryIDText2[8] = "\013 ID=%s";

const char x1_debugEntryHPMAXHPText[24] = "\013 HP   =%4d MAX HP=%4d";

const char x1_debugEntryEPMAXEPText[24] = "\013 EP   =%4d MAX EP=%4d";

const char x1_debugEntrySTRVITText[24] = "\013 STR  =%4d VIT   =%4d";

const char x1_debugEntryEATKEDEFText[24] = "\013 EATK =%4d EDEF  =%4d";

const char x1_debugEntryHITEVAText[24] = "\013 HIT  =%4d EVA   =%4d";

const char x1_debugEntryAGLMVTYPEText[24] = "\013 AGL  =%4d MVTYPE=%4d";

const char x1_debugEntryAAREADAREAText[24] = "\013 AAREA=%4d DAREA =%4d";

const char x1_debugEntryLVSIZEText[24] = "\013 LV   =%4d SIZE  =%s";

const char x1_debugEntryCOUNTECAPText[24] = "\013 COUNT=%4d ECAP  =%4d";

const char x1_debugEntryWEAKSPECText[24] = "\013 WEAK =%4x SPEC  =%4x";

const char x1_debugEntryINFOWEIGHTText[24] = "\013 INFO =%4x WEIGHT=%4d";

const char x1_debugEntryBRATEBNUMText[24] = "\013 BRATE=%4d BNUM  =%4d";

const char x1_debugEntryNORMText[24] = "\013 NORM =%4d %4d %4d";

const char x1_debugEntryJpText12[24] = "\013       %4d %4d %4d";

const char x1_debugEntryETHERText[24] = "\013 ETHER=%4d %4d %4d %4d";

const char x1_debugEntryJpText13[24] = "\013       %4d %4d %4d %4d";

const char x1_debugEntryPROTCText[24] = "\013 PROTC=%4x %4x %4x %4x";

const char x1_debugEntryJpText14[24] = "\013       %4x %4x %4x %4x";

const char x1_debugEntryEQUIPText2[16] = "\013 --EQUIP--";

const char x1_debugEntryAGWSText[16] = "\013 AGWS  =%s";

const char x1_debugEntryENGINEText[16] = "\013 ENGINE=%3d";

const char x1_debugEntryFRAMEText[16] = "\013 FRAME =%3d";

const char x1_debugEntryWPN0WIDText[24] = "\013 WPN0  =%3d WID =%s";

const char x1_debugEntryWPN1WIDText[24] = "\013 WPN1  =%3d WID =%s";

const char x1_debugEntryWPN2WIDText[24] = "\013 WPN2  =%3d WID =%s";

const char x1_debugEntryATT0Text[16] = "\013 ATT0  =%3d";

const char x1_debugEntryATT1Text[16] = "\013 ATT1  =%3d";

const char x1_debugEntryATT2Text[16] = "\013 ATT2  =%3d";

const char x1_debugEntryACC0Text[16] = "\013 ACC0  =%3d";

const char x1_debugEntryACC1Text[16] = "\013 ACC1  =%3d";

const char x1_debugEntryACC2Text[16] = "\013 ACC2  =%3d";

const char x1_debugEntrySPECText[40] = "\013 SPEC  =%3d %3d %3d %3d %3d %3d";

const char x1_debugEntryETH0Text[32] = "\013 ETH0  =%4d %4d %4d %4d";

const char x1_debugEntryETH4Text[32] = "\013 ETH4  =%4d %4d %4d %4d";

const char x1_debugEntryETH8Text[32] = "\013 ETH8  =%4d %4d %4d %4d";

const char x1_debugEntrySKILLText[24] = "\013 SKILL =%4d %4d %4d";

const char x1_debugEntryGAINText2[16] = "\013 --GAIN--";

const char x1_debugEntryEXPText[16] = "\013 EXP   =%8d";

const char x1_debugEntryMONEYText[16] = "\013 MONEY =%8d";

const char x1_debugEntryTPText[16] = "\013 TP    =%4d";

const char x1_debugEntryEPText[16] = "\013 EP    =%4d";

const char x1_debugEntrySPText[16] = "\013 SP    =%4d";

const char x1_debugEntryLAYGRPITEMText[32] = "\013 LAY =%3d GRP =%3d ITEM =%3d";

const char x1_debugEntryEXPText2[16] = "\013 EXP      =%8d";

const char x1_debugEntryNEXTEXPText[16] = "\013 NEXT EXP =%8d";

const char x1_debugEntryWOFSText[16] = "\013 W OFS    =%4d";

const char x1_debugEntryWCNTText[16] = "\013 W CNT    =%4d";

const char x1_debugEntryTPText2[16] = "\013 TP       =%4d";

const char x1_debugEntryEPText2[16] = "\013 EP       =%4d";

const char x1_debugEntrySPText2[16] = "\013 SP       =%4d";

const char x1_debugEntryGROWPARAText[32] = "\013 GROW PARA=%4d %4d %4d %4d";

const char x1_debugEntryJpText15[32] = "\013          =%4d %4d %4d %4d";
