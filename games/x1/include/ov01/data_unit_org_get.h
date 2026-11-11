#ifndef INCLUDE_OV01_DATA_UNIT_ORG_GET_H
#define INCLUDE_OV01_DATA_UNIT_ORG_GET_H

#include "ov01/calc.h"
#include "main/sdv.h"

/* dataUnitInitGet selects 0x34-byte records. dataUnitInitSet copies maxHp and
 * maxEp to the unit's current HP and EP. MCamGetAtkRange and MCamGetDefRange
 * read signed halfwords at +0x10 and +0x12, respectively; both ranges are
 * stored in hundredths. Other fields remain unmodeled. */
typedef struct UnitInitData {
    unsigned short maxHp; /* +0x00 */
    unsigned short maxEp; /* +0x02 */
    unsigned char unmodeled_04[0x10 - 0x04];
    short atkRange;
    short defRange;
    unsigned char unmodeled_14[0x1C - 0x14];
    unsigned short flags; /* +0x1C: bit 0x2000 is tested by dataSndStEdNumSub (ov01/tu013) */
    unsigned char unmodeled_1e[0x34 - 0x1E];
} UnitInitData;

UnitInitData *x1_dataUnitInitGet(int entry);

/*
 * The technique, weapon and ether records of the battle data file (batdat.bin) that
 * dataTecGet, dataWpnGet and dataEthGet return. Their layouts come from the disc. A byte
 * that two readers interpret differently carries both readings.
 */
typedef struct TecRecord {
    unsigned char attr;   /* +0x00: target and range bits (calcTrg2PE, calcAtkChk), & 3 the attribute the key guide names */
    signed char epCost;   /* +0x01: base term of calcTakeEpGet */
    unsigned short flags; /* +0x02: bit 0x800 rules out a counter, 0x100-0x400 knockback and hit rolls */
    signed char jobType;  /* +0x04: one of unitJobTypeAtk's eight job kinds, the effect type of the rules */
    signed char extraRow; /* +0x05: nonzero gives the key guide its second row, 1 doubles damage on a status */
    unsigned char powLevBase;       /* +0x06: base term of calcPowLevGet */
    signed char agility;            /* +0x07: base term of calcPlusAglGet */
    unsigned char statFlagKind[3];  /* +0x08: calcStatAtk's status tests */
    unsigned char unmodeled_0b[1];
    signed char statCategory; /* +0x0C */
    signed char statRate;     /* +0x0D */
    unsigned short statMask;  /* +0x0E */
    unsigned char unmodeled_10[1];
    signed char kind;      /* +0x11: the timeline selector, TEC_KIND_FIXED_AP fixes the AP cost */
    unsigned short attr2;  /* +0x12: the key guide's & 0xE0 and & 0x1F names, calcCrit's attribute */
    short motionId;        /* +0x14 */
    short effectNo;        /* +0x16: the effect scenarioEffCall starts (battle_init.c's TecFlagView) */
} TecRecord;

_Static_assert(sizeof(TecRecord) == 0x18, "a technique record of the battle data is 0x18 bytes");

typedef struct WpnRecord {
    short attack;                      /* +0x00: base term of calcWpnAtkGet */
    BattleDataS32 price;               /* +0x02: the shop price (MenuBoxMoneyGet) */
    unsigned short flags;              /* +0x06: bit 0x100 the weapon takes bullets (MenuBulletCheck, the shop's bullet panel) */
    unsigned short characterEquipMask; /* +0x08: bit 0x8000 >> (character - 1) may equip it */
    short motionType;                  /* +0x0A: 1 when the weapon slot loads its own technique motion */
    unsigned short categoryMask;       /* +0x0C: 0x4000 a character weapon, 0x2000 an A.G.W.S. weapon */
    unsigned char mountMask;           /* +0x0E: the A.G.W.S. mount positions it fits */
    signed char apCost;                /* +0x0F */
    unsigned char equipped;            /* +0x10: calcAttWpnChk's check */
    unsigned char equipWeight;         /* +0x11: counts against an A.G.W.S.'s weight limit */
    short wagl;                        /* +0x12: summed by MenuAgwsWaglGet, shown by the shop for an A.G.W.S. weapon */
    short tecId;                       /* +0x14 */
    unsigned char unmodeled_16[2];
    short dblAct;                 /* +0x18 */
    short bullet;                 /* +0x1A: the bullet a newly equipped weapon is loaded with, the one the shop names */
    short phyDefense;             /* +0x1C */
    unsigned short physicalArmor; /* +0x1E: the P.Arm the shop shows for an A.G.W.S. weapon */
} WpnRecord;

_Static_assert(sizeof(WpnRecord) == 0x20, "a weapon record of the battle data is 0x20 bytes");

typedef struct EthRecord {
    unsigned char unmodeled_00[2];
    unsigned short flags; /* +0x02: bit 0x2000 is tested by unitCmdEther, 0x4000 forbids a transfer in the ether menu */
    short capCost;        /* +0x04: the Wt the ether takes when it is set */
    short tecId;          /* +0x06: the technique of the ether */
    short pointCost;      /* +0x08: the E.Pts an evolution costs, half of it a transfer */
    unsigned char unmodeled_0a[2];
} EthRecord;

_Static_assert(sizeof(EthRecord) == 0x0C, "an ether record of the battle data is 0x0C bytes");

/* Callers pass the unit whose default weapon they want; the function
 * always returns 0 and ignores it. */
int x1_dataDefWpnGet(BattleUnit *unit);

/*
 * One 12-byte entry of the special-weapon table, terminated by a zero
 * tecId. dataTid2WepSp only reads tecId; dataFileLoadWepSp* read the words
 * at +0x04 and +0x08.
 */
typedef struct WepSpEntry {
    int tecId;    /* +0x00 */
    int weaponId; /* +0x04: stored to the unit's weaponId[2] */
    int unk8;     /* +0x08: its low byte goes to CalcUnitParam +0x5C */
} WepSpEntry;

/*
 * The battle's file areas, which the original had at fixed addresses. Model
 * area 0 (0x180000 bytes) is also where the field keeps the player's model
 * files, at the original's distances from its start: the animation at
 * 0x70800, the texture at 0xB1000, the face model at 0xB4000 and the face
 * texture at 0xE6000.
 */
void *x1_dataBattleModelArea(int slot);
/* The size of model area slot (motion 0) or motion area slot (motion 1): the original's, or
 * with raised 1 that of game.x1.limit.battle_file_areas. x1_dataBattleAreasRaised says which
 * the areas were made with. */
int x1_dataBattleAreaSize(int motion, int slot, int raised);
int x1_dataBattleAreasRaised(void);
/* The load address of status texture file `index` (0 status, 1 menu, 2 cursor). */
void *x1_dataXtxFileAdrGet(int index);
/* The block of texture memory of status texture window or palette index (0 to 0x12). */
unsigned short x1_dataXtxAdrGet(int index);

/* The battle's file loading. A read started with a NB function finishes on the file
 * layer's thread: dataCdSync returns the number of reads still running. Model and texture
 * files that land in the battle's areas get their twins registered when their read ends. */
int x1_dataCdSync(void);
void x1_dataCdSyncClear(void);
void x1_dataFileInfoInit(void);
void x1_dataBattleInit(void);
void x1_dataPlUnitInit(void);
void x1_dataBatDatLoad(void);
void x1_dataXtxLoad(void);
void x1_dataMapLoad(int mapNo);
void *x1_dataMapLoadAdrGet(int mapNo);
void *x1_dataMapCameraAdrGet(int mapNo);
void x1_dataUnitInitSet(BattleUnit *unit, int charaId);
int x1_dataUnitFileLoad(BattleUnit *unit, int charaId);
/* The kind of a weapon's technique, 0 (the byte the original read) for a weapon without one. */
int x1_dataUnitFileTecKind(int tecId);
void x1_dataUnitFileLoad2(BattleUnit *unit);
void x1_dataLeaderReload(void);
/* Returns 1 when the trigger is keyed at the current frame of the unit's motion, 2 when the
 * motion has the trigger at another frame, 0 otherwise. */
int x1_dataMtdRead(BattleUnit *unit, int trigger);

/* Pad 0's held (0), newly pressed (1) or repeated (2) buttons, or the virtual pad in
 * virtual pad mode. */
int x1_dataPadRead(int padNo);
void x1_dataVPadModeSet(int mode);
void x1_dataVPadSet(int virtualPad);

#endif /* INCLUDE_OV01_DATA_UNIT_ORG_GET_H */
