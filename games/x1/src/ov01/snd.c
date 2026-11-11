/*
 * Battle sound (OV01 original TU 13, 34 functions): the music sets, the sound containers of
 * the units and the effects, the choice of the sound bank a sound plays from, and the
 * transfer of a bank to the sound driver.
 *
 * A sound container is read whole into its own block of the game memory and stays disc
 * layout: the "seds" and "swdm" blocks of each bank are found through accessors that add the
 * container's base to its offsets and check them against the loaded size. The blocks live
 * until the registration is removed, the next load replaces them or sndRelease frees them.
 */
#include "common.h"
#include "shared.h"
#include "ov01/actor.h"
#include "ov01/data_unit_org_get.h"
#include "snd.h"
#include "zohar/zmem.h"

#include <string.h>

extern int x1_dataFileLoadNB(const char *filename, void *destination);

#define SND_MU_VOLUME_MAX 0x7F
#define SND_MU_FADE_TIME 2000
#define SND_MU_SET_COUNT 3

/* CD reads come in whole 2048-byte sectors. */
#define SND_SECTOR_SIZE 0x800
#define SND_SECTOR_SHIFT 11
#define SND_SECTOR_ROUND_BIAS (SND_SECTOR_SIZE - 1)
#define SND_SECTOR_ROUND_NEG_BIAS (SND_SECTOR_SIZE * 2 - 2)

/* The tags a sound-effect bank's "sed" and "swd" blocks start with (the
 * little-endian words of the ASCII tags), the size word of a block and the largest "sed"
 * block. */
#define SND_SED_TAG 0x73646573
#define SND_SWD_TAG 0x6D647773
#define SND_BLOCK_SIZE_WORD 0x08
#define SND_SED_MAX_SIZE 0x10000

/* Sound-effect id of the damage sound, which plays once per damage bank. */
#define SND_SE_ID_DAMAGE 2
#define SND_DMG_BANK_COUNT 3
#define SND_DMG_BANK_FIRST 4
#define SND_SYS_SE_COUNT 0x26
#define SND_MONS_ID_RANGE_LEN 0x24U
#define SND_SE_AGWS_BANK_COUNT 3
/* The sound banks of the driver that the battle sends units' sounds to (sndBankGet). */
#define SND_BATTLE_BANK_FIRST 1
#define SND_BATTLE_BANK_LAST (SND_DMG_BANK_FIRST + SND_DMG_BANK_COUNT - 1)
/* Sound ids sndConvSe and sndConvHitSe return for the two heavier reaction
 * categories (normal indices 3 and 5). */
#define SND_SE_REACT_HEAVY 0x21
#define SND_SE_HIT_HEAVY 0x22
/* The size of a sound file name without its directory and extension. */
#define SND_SE_NAME_SIZE 16

/* Character id ranges: the boss range is CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN
 * up to CALC_SPECIAL_MODEL_CHARACTER_ID_END (exclusive, include/ov01/calc.h);
 * enemy ids start at SND_CHARA_ID_ENEMY_FIRST. */
#define SND_CHARA_ID_ENEMY_FIRST 0x97

/* The same bit value on CalcUnitParam.flags means AGWS, not enemy. */
#define SND_SE_UNIT_FLAG_AGWS 0x40u

/* Loaded sound-effect bank metadata: sndSeDat is the shared record of the start and end
 * voices and the effect sounds, sndSeRegDat the registrations of the units. */
extern SndSeRegDat x1_sndSeDat;
extern SndSeRegDat x1_sndSeRegDat[SND_SE_REG_COUNT];

/*
 * The game memory of the loaded sound files. It survives a load of the overlay, which
 * restores the overlay's data, so that the blocks can still be freed.
 */
#if defined(__APPLE__)
#define SND_KEPT_DATA __attribute__((section("__DATA,x1keep")))
#else
#define SND_KEPT_DATA __attribute__((section("x1keep")))
#endif
static ZmemScope *sndScope SND_KEPT_DATA = 0;

static void sndNameAppend(char *name, const char *text);
static void sndNameSet(char *name, const char *text);

/* ---- Loaded blocks and container accessors ---- */

/* A file's size rounded up to whole CD sectors, as the original recorded it. */
static int sndSectorSize(int fileSize) {
    int withSlack = fileSize + SND_SECTOR_ROUND_BIAS;

    if (withSlack < 0) {
        withSlack = fileSize + SND_SECTOR_ROUND_NEG_BIAS;
    }
    return (withSlack >> SND_SECTOR_SHIFT) << SND_SECTOR_SHIFT;
}

/* Frees a block of the sound files. */
static void sndBlockFree(void **block) {
    if (*block != 0) {
        zmem_free(*block);
        *block = 0;
    }
}

/* A block for a file of fileSize bytes, rounded up to whole sectors. Null when there is no
 * file or no memory. */
static void *sndBlockAlloc(int fileSize, const char *tag) {
    void *block;

    if (fileSize <= 0) {
        return 0;
    }
    if (sndScope == 0) {
        sndScope = zmem_scope_open(ZMEM_OVERLAY, "x1 battle sound");
    }
    block = sndScope != 0 ? zmem_alloc(sndScope, (size_t)sndSectorSize(fileSize), 64, tag) : 0;
    if (block == 0) {
        printf("** snd: no memory for %d bytes\n", fileSize);
    }
    return block;
}

/* Frees the files of one sound load. */
static void sndLoadFree(SndSeLoadWork *work) {
    sndBlockFree(&work->dest);
    work->size = 0;
    work->fileSize = 0;
}

/* The little-endian word at offset of a loaded container, 0 when it lies outside. */
static unsigned int sndContainerWord(const SndSeLoadWork *work, unsigned int offset) {
    const unsigned char *bytes = work->dest;

    if (bytes == 0 || offset > (unsigned int)work->fileSize || work->fileSize - offset < 4) {
        return 0;
    }
    return bytes[offset] | (bytes[offset + 1] << 8) | (bytes[offset + 2] << 16) | ((unsigned int)bytes[offset + 3] << 24);
}

/* The number of banks a loaded container holds: half its offset words, as many as fit. */
static int sndContainerBankCount(const SndSeLoadWork *work) {
    unsigned int pairs = sndContainerWord(work, SND_CONTAINER_COUNT_WORD) / 2;
    unsigned int room = work->fileSize > SND_CONTAINER_OFFSETS ? (work->fileSize - SND_CONTAINER_OFFSETS) / 8 : 0;

    return (int)(pairs < room ? pairs : room);
}

/*
 * Block `which` (0 the "sed", 1 the "swd") of bank `bank` of a loaded container: the base
 * plus its offset. Null when the offset leaves no room for the block's header.
 */
static void *sndContainerBlock(const SndSeLoadWork *work, int bank, int which) {
    unsigned int offset = sndContainerWord(work, SND_CONTAINER_OFFSETS + bank * 8 + which * 4);

    if (bank < 0 || bank >= sndContainerBankCount(work) || offset < SND_CONTAINER_OFFSETS ||
        offset > (unsigned int)work->fileSize || work->fileSize - offset < 16) {
        printf("** snd: bank %d of the container outside the file\n", bank);
        return 0;
    }
    return (unsigned char *)work->dest + offset;
}

/* The little-endian word at offset of a block. */
static unsigned int sndBlockWord(const void *block, int offset) {
    const unsigned char *bytes = (const unsigned char *)block + offset;

    return bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | ((unsigned int)bytes[3] << 24);
}

/* Whether block, with the size of its header, lies inside the container of bank. */
static int sndBlockInside(const SndSeRegBank *bank, const void *block) {
    const unsigned char *base = bank->work.dest;
    const unsigned char *start = block;
    unsigned int size;

    if (base == 0 || start < base || start - base > bank->work.fileSize - 16) {
        return 0;
    }
    size = sndBlockWord(block, SND_BLOCK_SIZE_WORD);
    return size <= (unsigned int)(bank->work.fileSize - (start - base));
}

/* Clears the sound-effect records and frees every loaded sound file. */
void x1_sndInit(void) {
    int i;

    if (sndScope != 0) {
        zmem_scope_close(sndScope);
        sndScope = 0;
    }
    for (i = 0; i < SND_SE_REG_COUNT; i++) {
        memset(&x1_sndSeRegDat[i], 0, sizeof(SndSeRegDat));
    }
    memset(&x1_sndSeDat, 0, sizeof(SndSeRegDat));
    memset(&x1_sndMuDat, 0, sizeof(SndMuData));
}

/*
 * Ends the battle's sound: clears the sound banks the battle sends its units' sounds to and
 * frees every loaded sound file with the records.
 */
void x1_sndRelease(void) {
    int bank;

    for (bank = SND_BATTLE_BANK_FIRST; bank <= SND_BATTLE_BANK_LAST; bank++) {
        x1_xglSoundSendEffect(0, 0, bank);
    }
    x1_sndInit();
}

extern int x1_dmgBankOffs[SND_DMG_BANK_COUNT];
extern int x1_dmgBankStat[SND_DMG_BANK_COUNT];
extern int x1_ctrlId;

void x1_sndInit2(void) {
    int i;

    for (i = 0; i < SND_DMG_BANK_COUNT; i++) {
        x1_dmgBankOffs[i] = 0;
        x1_dmgBankStat[i] = 0;
    }
    x1_ctrlId = 0;
}

/* Start/end condition codes: the words of a btst (battle start) or bted
 * (battle end) record's condition list, evaluated by dataSndStEdNumSub. */
enum SndStEdCond {
    SND_STED_COND_NEVER = 0,
    SND_STED_COND_ALWAYS = 1,
    SND_STED_COND_UNIT_ID_2 = 2,
    SND_STED_COND_UNIT_ID_3 = 3,
    SND_STED_COND_STAT = 4,
    SND_STED_COND_ETHER = 5,
    SND_STED_COND_MONS_FLAG = 6,
    SND_STED_COND_IDOL2 = 7,
    SND_STED_COND_UNIT_TBL_FLAG = 8,
    SND_STED_COND_MONS_RANGE = 9,
    SND_STED_COND_MONS_A2 = 10,
    SND_STED_COND_MONS_AA = 11,
    SND_STED_COND_MONS_AC = 12,
    /* Codes from here up take the whole pick (dataSndStEdNum). */
    SND_STED_COND_OVERRIDE_FIRST = 7,
    SND_STED_COND_COUNT = 8
};

typedef struct SndStEdData {
    int unitId;
    const char *name;
    int condition[SND_STED_COND_COUNT];
} SndStEdData;

extern int x1_dataSndStEdNumSub(BattleUnit *unit, int condition);
extern int x1_rnd(int maximum);

/* The caller selects btst/bted records; every live record starts with the
 * unconditional condition 1, so at least one candidate is always written.
 * dataSndStEdNameGet passes its type argument as a third word; this body never
 * reads it. */
int x1_dataSndStEdNum(SndStEdData *data, BattleUnit *unit, int type) {
    int candidate[8];
    int index;
    int count;
    int *conditions;
    int *condition;

    conditions = data->condition;
    count = 0;
    for (index = 0; index < SND_STED_COND_COUNT; index++) {
        condition = &conditions[index];
        if (x1_dataSndStEdNumSub(unit, *condition)) {
            if (*condition >= SND_STED_COND_OVERRIDE_FIRST) {
                candidate[0] = index + 1;
                count = 1;
                break;
            }
            candidate[count] = index + 1;
            count++;
        }
    }
    return candidate[x1_rnd(count - 1)];
}

extern int x1_monsSetNoGet(void);
extern void *x1_thinkMonsTblGet(int monsSetNo);
extern int x1_unitIdChk(int side, int id);
extern int x1_dataEtherLearnGet(int cid, int id);
extern int x1_MenuScenarioNoGet(void);
extern int x1_calcIdol2Chk(BattleUnit *unit);
extern int x1_unitTblGet(int side, BattleUnit ***table);

/* One record of the monster-set table: the monster id, then three halfwords
 * the code never reads. */
typedef struct {
    short id;
    short unmodeled_02[3];
} SndMonsEnt;

/*
 * Evaluates one start/end condition code for unit; nonzero means it holds.
 * Codes 2 and 3 test side-0 unit ids, 4 and 5 the stat or ether learn table,
 * 7 calcIdol2Chk(unit). Code 6 needs unitIdChk(0, 2), scenario 10 or later and
 * a monster-set entry with init flag 0x2000. Code 8 tests flag 0x80 on side-0
 * units; codes 9 to 12 scan the monster set for their ids.
 */
int x1_dataSndStEdNumSub(BattleUnit *unit, int condition) {
    int ret;
    SndMonsEnt *m;
    BattleUnit **tbl;
    BattleUnit **t;
    int n;
    int i;
    int x;
    int one;
    UnitInitData *d;

    ret = 0;
    m = x1_thinkMonsTblGet(x1_monsSetNoGet());
    switch (condition) {
    case SND_STED_COND_NEVER: break;
    case SND_STED_COND_UNIT_ID_2: x = x1_unitIdChk(0, 2); goto chk;
    case SND_STED_COND_UNIT_ID_3: x = x1_unitIdChk(0, 3); goto chk;
    case SND_STED_COND_ETHER:
        if (x1_dataEtherLearnGet(6, 0x2B)) {
            ret = 1;
            break;
        }
        x = x1_dataEtherLearnGet(6, 0x2E);
        goto chk;
    case SND_STED_COND_STAT:
        if (x1_calcStatGet(unit, 7, 2)) {
            ret = 1;
            break;
        }
        x = x1_calcStatGet(unit, 7, 1);
        goto chk;
    case SND_STED_COND_MONS_FLAG:
        if (!x1_unitIdChk(0, 2))
            break;
        if (x1_MenuScenarioNoGet() < 10)
            break;
        for (i = 0; m != 0 && m[i].id != 0; i++) {
            d = x1_dataUnitInitGet(m[i].id);
            if (d->flags & 0x2000)
                ret = 1;
        }
        return ret;
    case SND_STED_COND_IDOL2:
        x = x1_calcIdol2Chk(unit);
    chk:
        if (!x)
            break;
    case SND_STED_COND_ALWAYS: ret = 1; break;
    /* Holds when any non-null unit of side 0 has flag 0x80 in its work flags. */
    case SND_STED_COND_UNIT_TBL_FLAG:
        n = x1_unitTblGet(0, &tbl);
        i = 0;
        if (n > 0) {
            t = tbl;
            one = 0;
            do {
                if (*t != 0) {
                    one = 1;
                    if ((*t)->work->flags & 0x80)
                        ret = one;
                }
                i++;
                t++;
            } while (i < n);
            return ret;
        }
        break;
    /* Monster-set scans: each returns whether the set holds a matching id. */
    case SND_STED_COND_MONS_RANGE:
        for (i = 0; m != 0 && m[i].id != 0; i++) {
            if ((unsigned short)m[i].id - SND_CHARA_ID_ENEMY_FIRST < SND_MONS_ID_RANGE_LEN)
                ret = 1;
        }
        return ret;
    case SND_STED_COND_MONS_A2:
        for (i = 0; m != 0 && m[i].id != 0; i++) {
            if (m[i].id == 0xA2)
                ret = 1;
        }
        return ret;
    case SND_STED_COND_MONS_AA:
        for (i = 0; m != 0 && m[i].id != 0; i++) {
            if (m[i].id == 0xAA)
                ret = 1;
        }
        return ret;
    case SND_STED_COND_MONS_AC:
        for (i = 0; m != 0 && m[i].id != 0; i++) {
            if (m[i].id == 0xAC)
                ret = 1;
        }
        return ret;
    default: break;
    }
    return ret;
}

static SndStEdData btst[7];
static SndStEdData bted[7];

/*
 * Builds the battle-start voice name for unit from the btst table (type 0x18)
 * or the battle-end one from the bted table (other types). Each record whose unitId is the unit's
 * charaId copies its name and appends one digit: '0' plus the sum of the
 * dataSndStEdNum picks so far.
 */
char *x1_dataSndStEdNameGet(char *name, BattleUnit *unit, int type) {
    SndStEdData *data;
    SndStEdData *table;
    char num[2];
    SndStEdData **pdata;
    short charaId;
    int n;

    charaId = x1_calcUPGet(unit)->charaId;
    num[0] = '0';
    num[1] = '\0';
    if (type == SND_SE_TYPE_STED_BTST) {
        table = btst;
    } else {
        table = bted;
    }
    if (table->unitId != 0) {
        for (data = table; data->unitId != 0; data++) {
            /* Read through a pointer to the record, as the original does. */
            pdata = &data;
            if ((*pdata)->unitId == charaId) {
                n = x1_dataSndStEdNum(*pdata, unit, type);
                num[0] += n;
                sndNameSet(name, (*pdata)->name);
                sndNameAppend(name, num);
            }
        }
    }
    return name;
}

typedef struct {
    unsigned char unmodeled_00[0x11]; /* +0x00 */
    signed char category;             /* +0x11 */
    unsigned char unmodeled_12[4];    /* +0x12 */
    short spid;                       /* +0x16 */
} TecData;
/* dataTecGet and dataWpnGet return the records of data_unit_org_get.h, read here through
 * the views TecData and SndWpnData. */
extern TecRecord *x1_dataTecGet(int tecId);
/* The weapon record of data_unit_org_get.c as far as this file reads it. */
typedef struct {
    unsigned char unmodeled_00[0x14]; /* +0x00 */
    short tecId;                      /* +0x14: the weapon's technique */
} SndWpnData;
extern WpnRecord *x1_dataWpnGet(int index);
extern char *x1_sefGetEffectName(int effectNo);
/* Defined below with the name tables. */
static const char *plChaBaseSeName[16];
static const char *plAgwsBaseSeName[16];
static const char *enemyBaseSeName[161];
static const char *plChaMidSeName[24];
static const char *plAgwsMidSeName[3];
static const char *enemyMidSeName[3];

/* The first character id of the A.G.W.S. and of the enemies. */
#define SND_CHARA_ID_AGWS_FIRST 17
#define SND_CHARA_ID_OTHER_FIRST 33

/*
 * The base name of a unit's sound files by character id: the party members from id 1, the
 * A.G.W.S. from id 17 and the enemies from id 33. The original read one table indexed by the
 * character id, whose entries ran on into the three tables. Null for a unit without sounds.
 */
static const char *sndUnitSeBaseName(int charaId) {
    if (charaId >= 1 && charaId < SND_CHARA_ID_AGWS_FIRST) {
        return plChaBaseSeName[charaId - 1];
    }
    if (charaId >= SND_CHARA_ID_AGWS_FIRST && charaId < SND_CHARA_ID_OTHER_FIRST) {
        return plAgwsBaseSeName[charaId - SND_CHARA_ID_AGWS_FIRST];
    }
    if (charaId >= SND_CHARA_ID_OTHER_FIRST && charaId < SND_CHARA_ID_OTHER_FIRST + 161) {
        return enemyBaseSeName[charaId - SND_CHARA_ID_OTHER_FIRST];
    }
    return 0;
}

/* Appends text to the name in a SND_SE_NAME_SIZE buffer, cutting what does not fit. */
static void sndNameAppend(char *name, const char *text) {
    size_t length = strlen(name);

    if (text != 0 && length < SND_SE_NAME_SIZE - 1) {
        strncat(name, text, SND_SE_NAME_SIZE - 1 - length);
    }
}

/* Replaces the name in a SND_SE_NAME_SIZE buffer with text. */
static void sndNameSet(char *name, const char *text) {
    name[0] = 0;
    sndNameAppend(name, text);
}

/* Lowers the ASCII letters of a name. */
static void sndNameLower(char *name) {
    for (; *name != 0; name++) {
        if (*name >= 'A' && *name <= 'Z') {
            *name = *name - 'A' + 'a';
        }
    }
}

/*
 * Writes the sound-effect name for seType of unit into name, lowercased. Types
 * below 0x1A are the unit's base name plus a mid name (battle start and end
 * voice names for 0x18 and 0x19 on player units); types 3 and up on units name the effect of
 * the matching weapon or technique. Types 0x1A and up name the effect
 * seType - 0x1A directly.
 */
char *x1_dataSndSeNameGet(char *name, BattleUnit *unit, int seType) {
    CalcUnitParam *up = x1_calcUPGet(unit);
    short charaId = up->charaId;
    const char *base = sndUnitSeBaseName(charaId);
    short id;
    short wpn;

    *name = 0;
    if (seType < SND_SE_TYPE_EFFECT_FIRST) {
        if (!(unit->work->flags & ACTOR_FLAG_ENEMY) && !(up->flags & SND_SE_UNIT_FLAG_AGWS) &&
            (charaId < CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN || charaId >= CALC_SPECIAL_MODEL_CHARACTER_ID_END)) {
            if ((unsigned int)(seType - SND_SE_TYPE_STED_BTST) < 2) {
                x1_dataSndStEdNameGet(name, unit, seType);
            } else if (base != 0 && (unsigned int)seType < 24) {
                sndNameSet(name, base);
                sndNameAppend(name, plChaMidSeName[seType]);
            }
        } else if (up->flags & SND_SE_UNIT_FLAG_AGWS) {
            if (base != 0) {
                if ((unsigned int)seType < SND_SE_TYPE_SLOT_FIRST) {
                    sndNameSet(name, base);
                    sndNameAppend(name, plAgwsMidSeName[seType]);
                } else if (seType - SND_SE_TYPE_SLOT_FIRST < 3) {
                    wpn = up->weaponId[seType - SND_SE_TYPE_SLOT_FIRST];
                    if (wpn != 0) {
                        sndNameSet(name, x1_sefGetEffectName(((TecData *)x1_dataTecGet(((SndWpnData *)x1_dataWpnGet(wpn))->tecId))->spid));
                    }
                }
            }
        } else if (base != 0) {
            if ((unsigned int)seType < SND_SE_TYPE_SLOT_FIRST) {
                sndNameSet(name, base);
                sndNameAppend(name, enemyMidSeName[seType]);
            } else if (seType - SND_SE_TYPE_SLOT_FIRST < CALC_NORMAL_TECHNIQUE_COUNT) {
                id = up->normalTechniqueId[seType - SND_SE_TYPE_SLOT_FIRST];
                if (id != 0) {
                    /* The base name is written first and replaced at once, as in the original. */
                    sndNameSet(name, base);
                    sndNameSet(name, x1_sefGetEffectName(((TecData *)x1_dataTecGet(id))->spid));
                }
            }
        }
    } else {
        sndNameSet(name, x1_sefGetEffectName(seType - SND_SE_TYPE_EFFECT_FIRST));
    }
    sndNameLower(name);
    return name;
}

/* Returns the shared sound-effect registration sndSeDat. The callers pass the unit's charaId,
 * which it ignores. */
SndSeRegDat *x1_sndSeAdrGet(int id) {
    (void)id;
    return &x1_sndSeDat;
}

SndSeRegDat *x1_sndSeRegAdrChk(int id) {
    int i;

    for (i = 0; i < SND_SE_REG_COUNT; i++) {
        if (x1_sndSeRegDat[i].id == id) {
            return &x1_sndSeRegDat[i];
        }
    }
    return 0;
}

/*
 * Returns the registration for id. If none matches and id is below 0xBB, it
 * claims the first free slot in the id's half of sndSeRegDat (0..2 below 0x21,
 * 3..5 otherwise). Returns 0 when no slot is free or id is 0xBB or above.
 */
SndSeRegDat *x1_sndSeRegAdrGet(int id) {
    SndSeRegDat *found;
    int i;
    int x1_start;
    int end;

    found = x1_sndSeRegAdrChk(id);
    if (found != 0) {
        return found;
    }
    if (id >= CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN) {
        return 0;
    }
    if (id < SND_SE_REG_SPLIT_ID) {
        x1_start = 0;
        end = SND_SE_REG_HALF;
    } else {
        x1_start = SND_SE_REG_HALF;
        end = SND_SE_REG_COUNT;
    }
    for (i = x1_start; i < end; i++) {
        if (x1_sndSeRegDat[i].id == 0) {
            x1_sndSeRegDat[i].id = id;
            return &x1_sndSeRegDat[i];
        }
    }
    return 0;
}

/* Clears the registration for id, resets its bank types and frees its files. Returns 1 when found. */
int x1_sndSeRegRemove(int id) {
    int i;
    int j;

    for (i = 0; i < SND_SE_REG_COUNT; i++) {
        if (x1_sndSeRegDat[i].id == id) {
            x1_sndSeRegDat[i].id = 0;
            for (j = SND_SE_BANK_COUNT - 1; j >= 0; j--) {
                SndSeRegBank *bank = &x1_sndSeRegDat[i].bank[j];

                bank->work.seType = SND_SE_TYPE_NONE;
                bank->sed = 0;
                bank->swd = 0;
                sndLoadFree(&bank->work);
            }
            return 1;
        }
    }
    return 0;
}

/*
 * Reports whether seType has a registered bank for unit. A player-side unit
 * outside the boss charaId range (0xBB..0xC2) registers 1..4 and 23, a unit in
 * the 0x97..0xBA charaId range registers 1 and 2, and every other enemy
 * registers 1..5.
 */
int x1_sndSeRegChk(BattleUnit *unit, int seType) {
    int registered = 0;

    if (!(unit->work->flags & ACTOR_FLAG_ENEMY) && !(x1_calcUPGet(unit)->flags & SND_SE_UNIT_FLAG_AGWS) &&
        (x1_calcUPGet(unit)->charaId < CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN ||
         x1_calcUPGet(unit)->charaId >= CALC_SPECIAL_MODEL_CHARACTER_ID_END)) {
        if (seType > SND_SE_TYPE_NONE && (seType <= SND_SE_TYPE_AT2 || seType == SND_SE_TYPE_CV)) {
            registered = 1;
        }
    } else if (x1_calcUPGet(unit)->charaId >= SND_CHARA_ID_ENEMY_FIRST &&
               x1_calcUPGet(unit)->charaId < CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN) {
        if (seType < SND_SE_TYPE_SLOT_FIRST) {
            if (seType > SND_SE_TYPE_NONE) {
                registered = 1;
            }
        }
    } else if (seType <= SND_SE_TYPE_SLOT_LAST) {
        registered = seType > SND_SE_TYPE_NONE;
    }
    return registered;
}

extern int x1_xglCdGetFileSize(const char *name);
#define SND_FILE_NAME_SIZE 0x100
static char fileName[SND_FILE_NAME_SIZE];
static char *sndSeNameBase = "data\\yamamoto\\snd\\sed\\";
static char *sndSeNameExt = ".bin";
static char *sndMuNameBase = "data\\yamamoto\\snd\\smd\\";
static char *sndMuNameExt1 = ".SMD";
static char *sndMuNameExt2 = ".SWD";
static char *muName[3] = {"BATTLE1", "BATTLE2", "BATTLE3"};
static char *mu2Name[3] = {"JINGLE1", "JINGLE2", 0};

/* Format strings printed by the functions below. */
#define SND_SE_LOAD_SUB_ERROR_FORMAT "** dataSndSeLoadSub: err -> (%d) %d\n"
#define SND_SE_LOAD_SUB_SIZE_FORMAT "** SND read Size = %d\n"
#define SND_SE_REG_LOAD_SKIP_FORMAT "** dataSndSeRegLoad: skip %d\n"
#define SND_SE_PLAY_FORMAT "<< SE Play bank=%d id=%d no=%d %d >>\n"
#define SND_SE_STOP_FORMAT "<< SE Stop pack=%d >>\n"

typedef struct {
    int key;
    int value;
} SndConvRegPair;
typedef struct {
    SndConvRegPair pair[7];
} SndConvRegTable;
#define SND_MU_PLAY_FORMAT "<< MU Play no=%d >>\n"
#define SND_CONV_REG_TABLE ((SndConvRegTable){{{1, 0}, {2, 1}, {3, 2}, {4, 3}, {5, 4}, {0x17, 4}, {0, 0}}})

#define SND_SE_LOAD_SKIP_FORMAT "** dataSndSeLoad: skip %d %d\n"

/*
 * Loads the sound-effect file of seType for unit into a block of its own, which replaces the
 * load's previous block, and records the block's size rounded up to whole sectors. Returns 0
 * when the unit has no file name.
 */
int x1_dataSndSeLoadSub(BattleUnit *unit, int seType, SndSeLoadWork *work) {
    char name[SND_SE_NAME_SIZE];
    int fileSize;

    x1_dataSndSeNameGet(name, unit, seType);
    if (name[0] == 0) {
        printf(SND_SE_LOAD_SUB_ERROR_FORMAT, x1_calcUPGet(unit)->charaId, seType);
        work->seType = SND_SE_TYPE_NONE;
        return 0;
    }

    strcpy(fileName, sndSeNameBase);
    strcat(fileName, name);
    strcat(fileName, sndSeNameExt);
    sndLoadFree(work);
    fileSize = x1_xglCdGetFileSize(fileName);
    work->dest = sndBlockAlloc(fileSize, "battle sound container");
    if (work->dest != 0) {
        work->fileSize = fileSize;
        x1_dataFileLoadNB(fileName, work->dest);
    }
    work->size = sndSectorSize(fileSize);
    printf(SND_SE_LOAD_SUB_SIZE_FORMAT, work->size);
    work->seType = seType;
    return 1;
}

/*
 * Loads the sound-effect bank seType of unit into the shared record (sndSeAdrGet). A record
 * already holding this character and bank is skipped with a message; otherwise the record's
 * sed and swd blocks are cleared before the file is loaded, and the character id is stored
 * only on success.
 */
int x1_dataSndSeLoad(BattleUnit *unit, int seType) {
    short charaId = x1_calcUPGet(unit)->charaId;
    SndSeRegDat *dat = x1_sndSeAdrGet(charaId);
    SndSeRegBank *bank = &dat->bank[0];

    if (dat->id == charaId && bank->work.seType == seType) {
        printf(SND_SE_LOAD_SKIP_FORMAT, charaId, seType);
        return 1;
    }
    bank->swd = 0;
    bank->sed = 0;
    if (x1_dataSndSeLoadSub(unit, seType, &bank->work) == 0) {
        return 0;
    }
    dat->id = charaId;
    return 1;
}

/* Finds the sed and swd blocks of the first bank of the shared record's loaded file, unless
 * either is already set. */
void x1_dataSndSeLoad2(BattleUnit *unit) {
    SndSeRegDat *record = x1_sndSeAdrGet(x1_calcUPGet(unit)->charaId);
    SndSeRegBank *bank = &record->bank[0];

    if (bank->sed != 0 || bank->swd != 0) {
        return;
    }
    bank->sed = sndContainerBlock(&bank->work, 0, 0);
    bank->swd = sndContainerBlock(&bank->work, 0, 1);
}

/* Claims a sound registration for unit, loads its base file, then the three files of the
 * weapon banks when the unit is an A.G.W.S. */
int x1_dataSndSeRegLoad(BattleUnit *unit) {
    short charaId = x1_calcUPGet(unit)->charaId;
    SndSeRegDat *record;
    int seType;

    if (x1_sndSeRegAdrChk(charaId) != 0) {
        printf(SND_SE_REG_LOAD_SKIP_FORMAT, charaId);
        return 1;
    }
    record = x1_sndSeRegAdrGet(charaId);
    if (record == 0) {
        return 0;
    }
    if (x1_dataSndSeLoadSub(unit, SND_SE_TYPE_BASE, &record->bank[0].work) == 0) {
        return 0;
    }
    if (x1_calcUPGet(unit)->flags & SND_SE_UNIT_FLAG_AGWS) {
        for (seType = SND_SE_TYPE_SLOT_FIRST; seType <= SND_SE_TYPE_SLOT_LAST; seType++) {
            SndSeRegBank *bank = &record->bank[seType - 1];

            if (x1_dataSndSeLoadSub(unit, seType, &bank->work) == 0) {
                sndLoadFree(&bank->work);
                bank->work.seType = SND_SE_TYPE_NONE;
            }
        }
    }
    record->id = charaId;
    return 1;
}

/*
 * Finds the sed and swd blocks of each bank of the unit's base file: bank i of the file goes
 * to bank record i. An A.G.W.S. also takes the first bank of each of its three weapon files.
 * The blocks lie inside the base file, whose bytes the bank records share.
 */
void x1_dataSndSeRegLoad2(BattleUnit *unit) {
    char name[SND_SE_NAME_SIZE];
    SndSeRegDat *record;
    SndSeLoadWork *base;
    SndSeRegBank *bank;
    int count;
    int i;

    x1_dataSndSeNameGet(name, unit, SND_SE_TYPE_BASE);
    if (name[0] == 0) {
        return;
    }
    record = x1_sndSeRegAdrGet(x1_calcUPGet(unit)->charaId);
    if (record == 0) {
        return;
    }
    base = &record->bank[0].work;
    count = sndContainerBankCount(base);
    if (count > SND_SE_BANK_COUNT) {
        printf("** snd: %d banks in a container of %d\n", count, SND_SE_BANK_COUNT);
        count = SND_SE_BANK_COUNT;
    }
    bank = &record->bank[0];
    for (i = 0; i < count; i++) {
        bank->sed = sndContainerBlock(base, i, 0);
        bank->swd = sndContainerBlock(base, i, 1);
        bank->work.seType = i + 1;
        bank++;
    }
    if (x1_calcUPGet(unit)->flags & SND_SE_UNIT_FLAG_AGWS) {
        for (i = SND_SE_AGWS_BANK_COUNT - 1; i >= 0 && bank < record->bank + SND_SE_BANK_COUNT; i--) {
            if (bank->work.seType != SND_SE_TYPE_NONE) {
                bank->sed = sndContainerBlock(&bank->work, 0, 0);
                bank->swd = sndContainerBlock(&bank->work, 0, 1);
            }
            bank++;
        }
    }
}

extern int x1_sndConvRegNo(int id);

/*
 * The mark of damage bank `bank` (4 to 6), set when its damage sound has played and cleared
 * by sndInit2. The original indexed dmgBankOffs by the bank number itself, past its three
 * entries, into the words that follow it.
 */
static int *sndDamageMark(int bank) {
    if (bank < SND_DMG_BANK_FIRST || bank >= SND_DMG_BANK_FIRST + SND_DMG_BANK_COUNT) {
        return 0;
    }
    return &x1_dmgBankStat[bank - SND_DMG_BANK_FIRST];
}

#define SND_SE_TRANS_SET_ERROR_FORMAT ">>>> SetTrans err\n"
#define SND_SE_TRANS_SED_TYPE_FORMAT "** sndSeTrans: err! sedType %X\n"
#define SND_SE_TRANS_SED_SIZE_FORMAT "** sndSeTrans: err! sedSize %d\n"
#define SND_SE_TRANS_SWD_TYPE_FORMAT "** sndSeTrans: err! swdType %X\n"
#define SND_SE_TRANS_RESULT_FORMAT "** sndSeTrans: %d %d\n"
#define SND_SE_TRANS_BANK_ERROR_FORMAT "** sndSeTrans: err -> (%d) %d\n"

/* The loaded file whose bytes hold bank: the bank's own load, or the base file of its
 * registration, whose banks share it. */
static const SndSeRegBank *sndBankFile(const SndSeRegDat *record, const SndSeRegBank *bank) {
    return bank->work.dest != 0 ? bank : &record->bank[0];
}

/*
 * Sends the sound-effect bank for seId of unit to the sound driver, taken from the unit's
 * registration (sndSeRegChk) or the shared sndSeDat record, into the bank sndBankGet picks.
 * Returns 0 when no file is loaded, the damage bank is already marked, or a "sed" or "swd"
 * block has a bad tag, an oversized "sed" or does not lie inside its file; otherwise sends
 * both and returns 1.
 */
int x1_sndSeTrans(BattleUnit *unit, int seId) {
    short charaId;
    const SndSeRegDat *record;
    const SndSeRegBank *bank;
    const SndSeRegBank *file;
    int regNo;
    int b;
    int r1;
    int r2;

    if (seId == 0) {
        return 0;
    }
    charaId = x1_calcUPGet(unit)->charaId;
    record = &x1_sndSeDat;
    bank = &x1_sndSeDat.bank[0];
    if (x1_sndSeRegChk(unit, seId) != 0) {
        record = x1_sndSeRegAdrGet(charaId);
        regNo = x1_sndConvRegNo(seId);
        bank = record != 0 && regNo >= 0 ? &record->bank[regNo] : 0;
    }
    if (bank == 0 || bank->work.seType == 0) {
        printf(SND_SE_TRANS_BANK_ERROR_FORMAT, charaId, seId);
        return 0;
    }
    file = sndBankFile(record, bank);
    b = x1_sndBankGet(unit, seId);
    if (seId == SND_SE_ID_DAMAGE && sndDamageMark(b) != 0 && *sndDamageMark(b) != 0) {
        printf(SND_SE_TRANS_SET_ERROR_FORMAT);
        return 0;
    }
    if (bank->sed == 0 || !sndBlockInside(file, bank->sed) || sndBlockWord(bank->sed, 0) != SND_SED_TAG) {
        printf(SND_SE_TRANS_SED_TYPE_FORMAT, bank->sed != 0 ? sndBlockWord(bank->sed, 0) : 0);
        return 0;
    }
    if (sndBlockWord(bank->sed, SND_BLOCK_SIZE_WORD) > SND_SED_MAX_SIZE) {
        printf(SND_SE_TRANS_SED_SIZE_FORMAT, sndBlockWord(bank->sed, SND_BLOCK_SIZE_WORD));
        return 0;
    }
    if (bank->swd == 0 || !sndBlockInside(file, bank->swd) || sndBlockWord(bank->swd, 0) != SND_SWD_TAG) {
        printf(SND_SE_TRANS_SWD_TYPE_FORMAT, bank->swd != 0 ? sndBlockWord(bank->swd, 0) : 0);
        return 0;
    }
    r1 = x1_xglSoundSendSed(bank->sed, b);
    r2 = x1_xglSoundSendSwd(bank->swd, b);
    printf(SND_SE_TRANS_RESULT_FORMAT, r1, r2);
    if (r1 < 0 || r2 < 0) {
        x1_SsdCheckSpuMemory(1);
    }
    return 1;
}

extern void x1_xglSoundEffectNormalID(int sound_id, int variant);

/* Plays a system sound identifier below SND_SYS_SE_COUNT on variant 0 and
 * reports whether the identifier was valid. */
int x1_sndSysSePlay(int soundId) {
    if (soundId >= SND_SYS_SE_COUNT) {
        return 0;
    }
    x1_xglSoundEffectNormalID(soundId, 0);
    return 1;
}

/*
 * Starts sound-effect id on the unit's bank (sndBankGet). A damage sound (id 2)
 * plays once per bank: the first one marks the bank in dmgBankStat and later
 * ones on that bank are dropped. Only the other sounds advance ctrlId.
 */
int x1_sndSePlay(BattleUnit *unit, int id, int no) {
    int bank;
    int *mark;

    if (id == 0) {
        return 0;
    }
    bank = x1_sndBankGet(unit, id);
    mark = sndDamageMark(bank);
    if (id == SND_SE_ID_DAMAGE && mark != 0) {
        if (*mark != 0) {
            return 0;
        }
        *mark = 1;
    }
    x1_xglSoundEffectNormalID((bank << 16) | no, x1_ctrlId);
    printf(SND_SE_PLAY_FORMAT, bank, id, no, x1_ctrlId);
    if (id != SND_SE_ID_DAMAGE) {
        x1_ctrlId++;
    }
    return 1;
}

extern void x1_xglSoundEffectStopID(int sound_id, int flags);

/*
 * Stops the sounds of the bank that sound-effect id of unit plays from when pack is nonzero.
 * The original called sndBankGet without arguments, so it took the unit and the id from its
 * own two arguments.
 */
int x1_sndSeStop(BattleUnit *unit, int pack) {
    int stopped = 0;

    if (pack != 0) {
        x1_xglSoundEffectStopID(x1_sndBankGet(unit, pack) << 0x10, 0);
        printf(SND_SE_STOP_FORMAT, pack);
        stopped = 1;
    }
    return stopped;
}

/*
 * Searches the sentinel-terminated conversion pair table for id and returns its
 * mapped register number, or -1.
 */
int x1_sndConvRegNo(int id) {
    SndConvRegTable table;
    int i;

    table = SND_CONV_REG_TABLE;
    for (i = 0; table.pair[i].key != 0; i++) {
        if (table.pair[i].key == id) {
            return table.pair[i].value;
        }
    }
    return -1;
}

/*
 * Picks the sound-effect bank a sound id plays from. Ids 5..22 of a player-side
 * unit (not enemy, not AGWS, not a boss) use bank 2, as do ids 24 and up and
 * ids 3..7 of an enemy; id 1 uses bank 3 and the other ids except 2 use bank 1.
 * The damage sound (id 2) takes one of banks 4..6: the one dmgBankOffs holds for
 * its charaId, else the first free one (claimed here), else bank 4.
 */
int x1_sndBankGet(BattleUnit *unit, int id) {
    int bank;
    int i;

    if (id >= 5 && id < 23 && !(unit->work->flags & ACTOR_FLAG_ENEMY) &&
        !(x1_calcUPGet(unit)->flags & SND_SE_UNIT_FLAG_AGWS) &&
        (x1_calcUPGet(unit)->charaId < CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN ||
         x1_calcUPGet(unit)->charaId >= CALC_SPECIAL_MODEL_CHARACTER_ID_END)) {
        bank = 2;
    } else if (id >= 26 || id == 24 || id == 25 || (id >= 3 && id < 8 && (unit->work->flags & ACTOR_FLAG_ENEMY))) {
        bank = 2;
    } else if (id == 1) {
        bank = 3;
    } else if (id == SND_SE_ID_DAMAGE) {
        bank = SND_DMG_BANK_FIRST;
        for (i = 0; i < SND_DMG_BANK_COUNT; i++) {
            if (x1_dmgBankOffs[i] == x1_calcUPGet(unit)->charaId) {
                bank += i;
                break;
            }
        }
        if (i >= SND_DMG_BANK_COUNT) {
            for (i = 0; i < SND_DMG_BANK_COUNT; i++) {
                if (x1_dmgBankOffs[i] == 0) {
                    bank += i;
                    x1_dmgBankOffs[i] = x1_calcUPGet(unit)->charaId;
                    break;
                }
            }
        }
    } else {
        bank = 1;
    }
    return bank;
}

typedef struct {
    unsigned char unmodeled_00[0x10]; /* +0x00 */
    short spid;                       /* +0x10 */
} ItmData;
/* dataItmGet returns data_unit_org_get.c's item record, read here as ItmData. */
extern struct ItmRecord *x1_dataItmGet(int itmId);
extern int x1_dataSpecBaseGet(int charaId);
extern int x1_dataBakpBaseGet(int charaId);
#define SND_SPID_NORMAL 3
#define SND_SPID_SPECIAL 9
#define SND_SPID_BREAK 17
#define SND_SPID_EVENT 26
/* sndConvSpid modes: a technique, a technique's own index, an item's own index,
 * and the fixed sound. */
#define SND_SPID_MODE_TECHNIQUE 1
#define SND_SPID_MODE_TECH_EVENT 2
#define SND_SPID_MODE_ITEM_EVENT 3
#define SND_SPID_MODE_FIXED 9

/*
 * Resolves the sound-effect index a battle command plays:
 * a technique (mode 1) by its category, the technique's or the item's own
 * recorded index (modes 2 and 3) and a fixed one for mode 9; every other mode
 * has none.
 */
int x1_sndConvSpid(BattleUnit *unit, int mode, int tecId, int itmId) {
    short charaId;
    int spid = 0;
    int category;

    charaId = x1_calcUPGet(unit)->charaId;
    switch (mode) {
    case SND_SPID_MODE_TECHNIQUE:
        category = ((TecData *)x1_dataTecGet(tecId))->category;
        switch (category) {
        case 6: spid = (tecId - x1_dataBakpBaseGet(charaId)) + SND_SPID_BREAK; break;
        case 2: spid = (tecId - x1_dataSpecBaseGet(charaId)) + SND_SPID_SPECIAL; break;
        case 4:
        case 5: spid = itmId + SND_SPID_NORMAL; break;
        default: spid = x1_dataNormIdxGet(unit, tecId) + SND_SPID_NORMAL; break;
        }
        break;
    case SND_SPID_MODE_FIXED: spid = 2; break;
    case SND_SPID_MODE_TECH_EVENT: spid = ((TecData *)x1_dataTecGet(tecId))->spid + SND_SPID_EVENT; break;
    case SND_SPID_MODE_ITEM_EVENT: spid = ((ItmData *)x1_dataItmGet(itmId))->spid + SND_SPID_EVENT; break;
    }
    return spid;
}

/*
 * Returns SND_SE_REACT_HEAVY (0x21) for mode 1 on a non-enemy unit outside the
 * boss charaId range (0xBB..0xC2) when its normal index is 3 or 5; otherwise 1.
 */
int x1_sndConvSe(BattleUnit *unit, int mode, int seType) {
    int idx;
    int result = 1;

    if (mode == 1 && !(unit->work->flags & ACTOR_FLAG_ENEMY) && !(x1_calcUPGet(unit)->flags & SND_SE_UNIT_FLAG_AGWS) &&
        (x1_calcUPGet(unit)->charaId < CALC_SPECIAL_MODEL_CHARACTER_ID_BEGIN ||
         x1_calcUPGet(unit)->charaId >= CALC_SPECIAL_MODEL_CHARACTER_ID_END)) {
        idx = x1_dataNormIdxGet(unit, seType);
        if (idx != -1) {
            if (idx == 3 || idx == 5) {
                result = SND_SE_REACT_HEAVY;
            }
        }
    }
    return result;
}

/* Returns hit sound 0x22 for normal indices three or five under mode one;
 * otherwise returns two. */
int x1_sndConvHitSe(BattleUnit *unit, int mode, int seType) {
    int idx;
    int result = 2;

    if (mode == 1) {
        idx = x1_dataNormIdxGet(unit, seType);
        if (idx != -1) {
            if (idx == 3 || idx == 5) {
                result = SND_SE_HIT_HEAVY;
            }
        }
    }
    return result;
}

void x1_sndSeTransPlayObj(SndSePlayTask *task);

static int sndSeTransPlayTask(XglTaskPrefix *task) {
    x1_sndSeTransPlayObj((SndSePlayTask *)task);
    return 0;
}

/* Sends the bank for seId and, if that succeeds, queues a task that plays it with pan once
 * the sound driver has the bank. */
void x1_sndSeTransPlay(BattleUnit *unit, int seId, int pan) {
    SndSePlayTask *task;

    if (x1_sndSeTrans(unit, seId) != 0) {
        task = (SndSePlayTask *)x1_objEntryPure(sndSeTransPlayTask);
        if (task != 0) {
            task->unit = unit;
            task->seId = seId;
            task->pan = pan;
        }
    }
}

void x1_sndSeTransPlayObj(SndSePlayTask *task) {
    if (x1_SsdSpuDmaCompleted(0) != 0) {
        return;
    }
    x1_sndSePlay(task->unit, task->seId, task->pan);
    x1_objRemovePure(&task->node.base);
}

/*
 * Loads the sound files of music set mode into sndMuDat: the normal sequence,
 * the alternate one the set may not have, and the wave table, each into a block of
 * its own with its size rounded up to a 2048-byte CD sector. Returns whether the
 * set exists.
 */
int x1_dataSndMuLoad(int mode) {
    SndMuData *mu;
    int fileSize;

    if (mode >= SND_MU_SET_COUNT) {
        return 0;
    }
    mu = &x1_sndMuDat;
    sndBlockFree(&mu->smdNormal);
    sndBlockFree(&mu->smdAlt);
    sndBlockFree(&mu->swd);

    strcpy(fileName, sndMuNameBase);
    strcat(fileName, muName[mode]);
    strcat(fileName, sndMuNameExt1);
    fileSize = x1_xglCdGetFileSize(fileName);
    mu->smdNormal = sndBlockAlloc(fileSize, "battle music sequence");
    if (mu->smdNormal != 0) {
        x1_dataFileLoadNB(fileName, mu->smdNormal);
    }
    mu->smdSize = sndSectorSize(fileSize);

    /* The alternate sequence exists only for sets with a mu2Name entry. */
    mu->smdAltSize = 0;
    if (mu2Name[mode] != 0) {
        strcpy(fileName, sndMuNameBase);
        strcat(fileName, mu2Name[mode]);
        strcat(fileName, sndMuNameExt1);
        fileSize = x1_xglCdGetFileSize(fileName);
        mu->smdAlt = sndBlockAlloc(fileSize, "battle jingle sequence");
        if (mu->smdAlt != 0) {
            x1_dataFileLoadNB(fileName, mu->smdAlt);
        }
        mu->smdAltSize = sndSectorSize(fileSize);
    }

    /* The wave bank of the set. */
    strcpy(fileName, sndMuNameBase);
    strcat(fileName, muName[mode]);
    strcat(fileName, sndMuNameExt2);
    fileSize = x1_xglCdGetFileSize(fileName);
    mu->swd = sndBlockAlloc(fileSize, "battle music wave bank");
    if (mu->swd != 0) {
        x1_dataFileLoadNB(fileName, mu->swd);
    }
    mu->mode = mode;
    mu->swdSize = sndSectorSize(fileSize);
    return 1;
}

/* These initialized data objects occupy .data in the overlay even though
 * their original file bytes are all zero. Their types and extents follow the
 * existing field accesses and exact original symbol sizes. */
SndSeRegDat x1_sndSeRegDat[SND_SE_REG_COUNT] = {0};
SndSeRegDat x1_sndSeDat = {0};
SndMuData x1_sndMuDat = {0};
int x1_ctrlId = 0;
int x1_dmgBankOffs[SND_DMG_BANK_COUNT] = {0};
int x1_dmgBankStat[SND_DMG_BANK_COUNT] = {0};

/* Sends the normal sequence and wave table for mode 0, else the alternate
 * sequence. Returns 1. */
int x1_sndMuTrans(int mode) {
    if (mode == 0) {
        x1_xglSoundSendSmd(x1_sndMuDat.smdNormal);
        x1_xglSoundSendSwd(x1_sndMuDat.swd, -1);
    } else {
        x1_xglSoundSendSmd(x1_sndMuDat.smdAlt);
    }
    return 1;
}

int x1_sndMuPlay(void) {
    x1_xglSoundSequenceNormal(SND_MU_VOLUME_MAX);
    return 1;
}

int x1_sndMuStop(void) {
    x1_xglSoundSequenceFadeOut(SND_MU_FADE_TIME);
    return 1;
}

void x1_sndMuFadeIn(void) {
    x1_xglSoundSequenceNormal3(0, SND_MU_VOLUME_MAX, SND_MU_FADE_TIME);
}

void x1_sndMuTransPlayObj(ObjectTask *task);

static int sndMuTransPlayTask(XglTaskPrefix *task) {
    x1_sndMuTransPlayObj((ObjectTask *)task);
    return 0;
}

/* Sends music set mode and queues sndMuPlay once the sound driver has its data. */
void x1_sndMuTransPlay(int mode) {
    if (x1_sndMuTrans(mode) != 0) {
        printf(SND_MU_PLAY_FORMAT, mode);
        x1_objEntryPure(sndMuTransPlayTask);
    }
}

void x1_sndMuTransPlayObj(ObjectTask *task) {
    if (x1_SsdSpuDmaCompleted(0) != 0) {
        return;
    }
    x1_sndMuPlay();
    x1_objRemovePure(task);
}

extern const char x1_sndCSText[8];
extern const char x1_sndKMText[8];
extern const char x1_sndSOText[8];
extern const char x1_sndZ8Text[8];
extern const char x1_sndMOText[8];
extern const char x1_sndJRText[8];
extern const char x1_sndBGText[8];
extern const char x1_sndVX01Text[8];
extern const char x1_sndVX02Text[8];
extern const char x1_sndVX03Text[8];
extern const char x1_sndVX04Text[8];
extern const char x1_sndVX06Text[8];
extern const char x1_sndAG02Text[8];
extern const char x1_sndAG04Text[8];
extern const char x1_sndAG05Text[8];
extern const char x1_sndGUNO001Text[8];
extern const char x1_sndGUNO002Text[8];
extern const char x1_sndGUNO003Text[8];
extern const char x1_sndGUNO004Text[8];
extern const char x1_sndGUNO005Text[8];
extern const char x1_sndGUNO006Text[8];
extern const char x1_sndGUNO007Text[8];
extern const char x1_sndGUNO008Text[8];
extern const char x1_sndGUNO009Text[8];
extern const char x1_sndGUNO010Text[8];
extern const char x1_sndGUNO011Text[8];
extern const char x1_sndGUNO012Text[8];
extern const char x1_sndGUNO013Text[8];
extern const char x1_sndGUNO014Text[8];
extern const char x1_sndGUNO015Text[8];
extern const char x1_sndGUNO016Text[8];
extern const char x1_sndGUNO017Text[8];
extern const char x1_sndGUNO018Text[8];
extern const char x1_sndGUNO019Text[8];
extern const char x1_sndGUNO020Text[8];
extern const char x1_sndGUNO021Text[8];
extern const char x1_sndGUNO022Text[8];
extern const char x1_sndGUNO023Text[8];
extern const char x1_sndGUNO024Text[8];
extern const char x1_sndGUNO025Text[8];
extern const char x1_sndGUNO101Text[8];
extern const char x1_sndGUNO102Text[8];
extern const char x1_sndGUNO103Text[8];
extern const char x1_sndGUNO114Text[8];
extern const char x1_sndFEMA001Text[8];
extern const char x1_sndFEMA002Text[8];
extern const char x1_sndFEMA005Text[8];
extern const char x1_sndFERE001Text[8];
extern const char x1_sndFERE002Text[8];
extern const char x1_sndFERO001Text[8];
extern const char x1_sndFESO001Text[8];
extern const char x1_sndFESO002Text[8];
extern const char x1_sndFESO003Text[8];
extern const char x1_sndFESO004Text[8];
extern const char x1_sndUTMA001Text[8];
extern const char x1_sndUTMA002Text[8];
extern const char x1_sndUTMA003Text[8];
extern const char x1_sndUTMA004Text[8];
extern const char x1_sndUTMA005Text[8];
extern const char x1_sndUTMA006Text[8];
extern const char x1_sndUTMA007Text[8];
extern const char x1_sndUTMA008Text[8];
extern const char x1_sndUTMA009Text[8];
extern const char x1_sndUTMA011Text[8];
extern const char x1_sndUTMA012Text[8];
extern const char x1_sndUTMA013Text[8];
extern const char x1_sndUTRE002Text[8];
extern const char x1_sndUTRE003Text[8];
extern const char x1_sndUTRE004Text[8];
extern const char x1_sndUTRE005Text[8];
extern const char x1_sndUTRO001Text[8];
extern const char x1_sndUTRO002Text[8];
extern const char x1_sndUTRO003Text[8];
extern const char x1_sndUTRO004Text[8];
extern const char x1_sndUTRO005Text[8];
extern const char x1_sndUTRO006Text[8];
extern const char x1_sndUTRO007Text[8];
extern const char x1_sndUTSO001Text[8];
extern const char x1_sndUTSO002Text[8];
extern const char x1_sndUTSO003Text[8];
extern const char x1_sndUTSO004Text[8];
extern const char x1_sndUTSO005Text[8];
extern const char x1_sndUTSO006Text[8];
extern const char x1_sndUTSO007Text[8];
extern const char x1_sndMONS001Text[8];
extern const char x1_sndMONS002Text[8];
extern const char x1_sndMONS003Text[8];
extern const char x1_sndMONS004Text[8];
extern const char x1_sndMONS005Text[8];
extern const char x1_sndMONS006Text[8];
extern const char x1_sndMONS007Text[8];
extern const char x1_sndBOSS001Text[8];
extern const char x1_sndBOSS002Text[8];
extern const char x1_sndBOSS003Text[8];
extern const char x1_sndBOSS004Text[8];
extern const char x1_sndBOSS005Text[8];
extern const char x1_sndBOSS007Text[8];
extern const char x1_sndBOSS009Text[8];
extern const char x1_sndBOSS010Text[8];
extern const char x1_sndBOSS011Text[8];
extern const char x1_sndBOSS012Text[8];
extern const char x1_sndBOSS013Text[8];
extern const char x1_sndBOSS014Text[8];
extern const char x1_sndBOSS016Text[8];
extern const char x1_sndBOSS017Text[8];
extern const char x1_sndBOSS018Text[8];
extern const char x1_sndBOSS019Text[8];
extern const char x1_sndBOSS020Text[8];
extern const char x1_sndBOSS021Text[8];
extern const char x1_sndBOSS024Text[8];
extern const char x1_sndBOSS025Text[8];
extern const char x1_sndBOSS026Text[8];
extern const char x1_sndBOSS029Text[8];
extern const char x1_sndBOSS030Text[8];
extern const char x1_sndBOSS033Text[8];
extern const char x1_sndBOSS103Text[8];
extern const char x1_sndBOSS104Text[8];
extern const char x1_sndWP2Text[8];
extern const char x1_sndDMText[8];
extern const char x1_sndSP7Text[8];
extern const char x1_sndSP4Text[8];
extern const char x1_sndJpText[8];
extern const char x1_sndAT1Text[8];
extern const char x1_sndCVText[8];
extern const char x1_sndWP3Text[8];
extern const char x1_sndWP4Text[8];
extern const char x1_sndWP1Text[8];
extern const char x1_sndSP6Text[8];
extern const char x1_sndSP8Text[8];
extern const char x1_sndSP3Text[8];
extern const char x1_sndAT2Text[8];
extern const char x1_sndSP2Text[8];
extern const char x1_sndMVText[8];
extern const char x1_sndWP5Text[8];
extern const char x1_sndWP6Text[8];
extern const char x1_sndSP5Text[8];
extern const char x1_sndAT56Text[8];
extern const char x1_sndAT34Text[8];
extern const char x1_sndSP1Text[8];
extern const char x1_sndDText[8];
extern const char x1_sndMText[8];
extern const char x1_sndCsBstText[];
extern const char x1_sndKmBstText[];
extern const char x1_sndSoBstText[];
extern const char x1_sndZ8BstText[];
extern const char x1_sndMoBstText[];
extern const char x1_sndJrBstText[];
extern const char x1_sndCsBedText[];
extern const char x1_sndKmBedText[];
extern const char x1_sndSoBedText[];
extern const char x1_sndZ8BedText[];
extern const char x1_sndMoBedText[];
extern const char x1_sndJrBedText[];

static const char *plChaBaseSeName[16] = {x1_sndCSText, x1_sndKMText, x1_sndSOText, 0, x1_sndZ8Text, x1_sndMOText, x1_sndJRText, 0,
                                          0,         x1_sndBGText, 0,         0, 0,         0,         0,         0};

static const char *plAgwsBaseSeName[16] = {
    x1_sndVX01Text, x1_sndVX02Text, x1_sndVX03Text, x1_sndVX04Text, 0, x1_sndVX06Text, 0, x1_sndAG02Text,
    0,           x1_sndAG04Text, x1_sndAG05Text, 0,           0, 0,           0, 0};

static const char *enemyBaseSeName[161] = {0,
                                           x1_sndGUNO001Text,
                                           x1_sndGUNO002Text,
                                           x1_sndGUNO003Text,
                                           x1_sndGUNO004Text,
                                           x1_sndGUNO005Text,
                                           x1_sndGUNO006Text,
                                           x1_sndGUNO007Text,
                                           x1_sndGUNO008Text,
                                           x1_sndGUNO009Text,
                                           x1_sndGUNO010Text,
                                           x1_sndGUNO011Text,
                                           x1_sndGUNO012Text,
                                           x1_sndGUNO013Text,
                                           x1_sndGUNO014Text,
                                           x1_sndGUNO015Text,
                                           x1_sndGUNO016Text,
                                           x1_sndGUNO017Text,
                                           x1_sndGUNO018Text,
                                           x1_sndGUNO019Text,
                                           x1_sndGUNO020Text,
                                           x1_sndGUNO021Text,
                                           x1_sndGUNO022Text,
                                           x1_sndGUNO023Text,
                                           x1_sndGUNO024Text,
                                           x1_sndGUNO025Text,
                                           x1_sndGUNO101Text,
                                           x1_sndGUNO102Text,
                                           x1_sndGUNO103Text,
                                           x1_sndGUNO114Text,
                                           x1_sndFEMA001Text,
                                           x1_sndFEMA002Text,
                                           0,
                                           0,
                                           x1_sndFEMA005Text,
                                           0,
                                           x1_sndFERE001Text,
                                           x1_sndFERE002Text,
                                           0,
                                           x1_sndFERO001Text,
                                           x1_sndFESO001Text,
                                           x1_sndFESO002Text,
                                           x1_sndFESO003Text,
                                           x1_sndFESO004Text,
                                           x1_sndUTMA001Text,
                                           x1_sndUTMA002Text,
                                           x1_sndUTMA003Text,
                                           x1_sndUTMA004Text,
                                           x1_sndUTMA005Text,
                                           x1_sndUTMA006Text,
                                           x1_sndUTMA007Text,
                                           x1_sndUTMA008Text,
                                           x1_sndUTMA009Text,
                                           0,
                                           x1_sndUTMA011Text,
                                           x1_sndUTMA012Text,
                                           x1_sndUTMA013Text,
                                           0,
                                           0,
                                           x1_sndUTRE002Text,
                                           x1_sndUTRE003Text,
                                           x1_sndUTRE004Text,
                                           x1_sndUTRE005Text,
                                           0,
                                           x1_sndUTRO001Text,
                                           x1_sndUTRO002Text,
                                           x1_sndUTRO003Text,
                                           x1_sndUTRO004Text,
                                           x1_sndUTRO005Text,
                                           x1_sndUTRO006Text,
                                           x1_sndUTRO007Text,
                                           x1_sndUTSO001Text,
                                           x1_sndUTSO002Text,
                                           x1_sndUTSO003Text,
                                           x1_sndUTSO004Text,
                                           x1_sndUTSO005Text,
                                           x1_sndUTSO006Text,
                                           x1_sndUTSO007Text,
                                           x1_sndMONS001Text,
                                           x1_sndMONS002Text,
                                           x1_sndMONS003Text,
                                           x1_sndMONS004Text,
                                           x1_sndMONS005Text,
                                           x1_sndMONS006Text,
                                           x1_sndMONS007Text,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           x1_sndBOSS001Text,
                                           x1_sndBOSS002Text,
                                           x1_sndBOSS003Text,
                                           x1_sndBOSS004Text,
                                           x1_sndBOSS005Text,
                                           0,
                                           x1_sndBOSS007Text,
                                           0,
                                           x1_sndBOSS009Text,
                                           x1_sndBOSS010Text,
                                           x1_sndBOSS011Text,
                                           x1_sndBOSS012Text,
                                           x1_sndBOSS013Text,
                                           x1_sndBOSS014Text,
                                           0,
                                           x1_sndBOSS016Text,
                                           x1_sndBOSS017Text,
                                           x1_sndBOSS018Text,
                                           x1_sndBOSS019Text,
                                           x1_sndBOSS020Text,
                                           x1_sndBOSS021Text,
                                           0,
                                           0,
                                           x1_sndBOSS024Text,
                                           x1_sndBOSS025Text,
                                           x1_sndBOSS026Text,
                                           0,
                                           0,
                                           x1_sndBOSS029Text,
                                           x1_sndBOSS030Text,
                                           0,
                                           0,
                                           x1_sndBOSS033Text,
                                           x1_sndBOSS103Text,
                                           x1_sndBOSS104Text,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0,
                                           0};

static const char *plChaMidSeName[24] = {x1_sndJpText,   x1_sndMVText,   x1_sndDMText,   x1_sndAT1Text, x1_sndAT2Text, x1_sndAT34Text,
                                         x1_sndAT34Text, x1_sndAT56Text, x1_sndAT56Text, x1_sndSP1Text, x1_sndSP2Text, x1_sndSP3Text,
                                         x1_sndSP4Text,  x1_sndSP5Text,  x1_sndSP6Text,  x1_sndSP7Text, x1_sndSP8Text, x1_sndWP1Text,
                                         x1_sndWP2Text,  x1_sndWP3Text,  x1_sndWP4Text,  x1_sndWP5Text, x1_sndWP6Text, x1_sndCVText};

static const char *plAgwsMidSeName[3] = {x1_sndJpText, x1_sndMText, x1_sndDText};

static const char *enemyMidSeName[3] = {x1_sndJpText, x1_sndMText, x1_sndDText};

static SndStEdData btst[7] = {{.unitId = 1, .name = x1_sndCsBstText, .condition = {1, 1, 1, 1, 9, 0, 0, 0}},
                              {.unitId = 2, .name = x1_sndKmBstText, .condition = {1, 1, 3, 6, 9, 0, 0, 0}},
                              {.unitId = 3, .name = x1_sndSoBstText, .condition = {1, 1, 1, 2, 6, 10, 12, 9}},
                              {.unitId = 5, .name = x1_sndZ8BstText, .condition = {1, 1, 1, 11, 9, 0, 0, 0}},
                              {.unitId = 6, .name = x1_sndMoBstText, .condition = {1, 1, 1, 5, 11, 9, 0, 0}},
                              {.unitId = 7, .name = x1_sndJrBstText, .condition = {1, 1, 1, 12, 10, 9, 0, 0}},
                              {.unitId = 0, .name = 0, .condition = {0, 0, 0, 0, 0, 0, 0, 0}}};

static SndStEdData bted[7] = {{.unitId = 1, .name = x1_sndCsBedText, .condition = {1, 1, 1, 7, 0, 0, 0, 0}},
                              {.unitId = 2, .name = x1_sndKmBedText, .condition = {1, 1, 3, 7, 8, 0, 0, 0}},
                              {.unitId = 3, .name = x1_sndSoBedText, .condition = {1, 1, 1, 7, 8, 0, 0, 0}},
                              {.unitId = 5, .name = x1_sndZ8BedText, .condition = {1, 1, 1, 7, 0, 0, 0, 0}},
                              {.unitId = 6, .name = x1_sndMoBedText, .condition = {1, 1, 1, 4, 7, 0, 0, 0}},
                              {.unitId = 7, .name = x1_sndJrBedText, .condition = {1, 1, 1, 7, 0, 0, 0, 0}},
                              {.unitId = 0, .name = 0, .condition = {0, 0, 0, 0, 0, 0, 0, 0}}};

const char x1_sndBGText[8] = "BG";

const char x1_sndJRText[8] = "JR";

const char x1_sndMOText[8] = "MO";

const char x1_sndZ8Text[8] = "Z8";

const char x1_sndSOText[8] = "SO";

const char x1_sndKMText[8] = "KM";

const char x1_sndCSText[8] = "CS";

const char x1_sndAG05Text[8] = "AG_05";

const char x1_sndAG04Text[8] = "AG_04";

const char x1_sndAG02Text[8] = "AG_02";

const char x1_sndVX06Text[8] = "VX_06";

const char x1_sndVX04Text[8] = "VX_04";

const char x1_sndVX03Text[8] = "VX_03";

const char x1_sndVX02Text[8] = "VX_02";

const char x1_sndVX01Text[8] = "VX_01";

const char x1_sndBOSS104Text[8] = "BOSS104";

const char x1_sndBOSS103Text[8] = "BOSS103";

const char x1_sndBOSS033Text[8] = "BOSS033";

const char x1_sndBOSS030Text[8] = "BOSS030";

const char x1_sndBOSS029Text[8] = "BOSS029";

const char x1_sndBOSS026Text[8] = "BOSS026";

const char x1_sndBOSS025Text[8] = "BOSS025";

const char x1_sndBOSS024Text[8] = "BOSS024";

const char x1_sndBOSS021Text[8] = "BOSS021";

const char x1_sndBOSS020Text[8] = "BOSS020";

const char x1_sndBOSS019Text[8] = "BOSS019";

const char x1_sndBOSS018Text[8] = "BOSS018";

const char x1_sndBOSS017Text[8] = "BOSS017";

const char x1_sndBOSS016Text[8] = "BOSS016";

const char x1_sndBOSS014Text[8] = "BOSS014";

const char x1_sndBOSS013Text[8] = "BOSS013";

const char x1_sndBOSS012Text[8] = "BOSS012";

const char x1_sndBOSS011Text[8] = "BOSS011";

const char x1_sndBOSS010Text[8] = "BOSS010";

const char x1_sndBOSS009Text[8] = "BOSS009";

const char x1_sndBOSS007Text[8] = "BOSS007";

const char x1_sndBOSS005Text[8] = "BOSS005";

const char x1_sndBOSS004Text[8] = "BOSS004";

const char x1_sndBOSS003Text[8] = "BOSS003";

const char x1_sndBOSS002Text[8] = "BOSS002";

const char x1_sndBOSS001Text[8] = "BOSS001";

const char x1_sndMONS007Text[8] = "MONS007";

const char x1_sndMONS006Text[8] = "MONS006";

const char x1_sndMONS005Text[8] = "MONS005";

const char x1_sndMONS004Text[8] = "MONS004";

const char x1_sndMONS003Text[8] = "MONS003";

const char x1_sndMONS002Text[8] = "MONS002";

const char x1_sndMONS001Text[8] = "MONS001";

const char x1_sndUTSO007Text[8] = "UTSO007";

const char x1_sndUTSO006Text[8] = "UTSO006";

const char x1_sndUTSO005Text[8] = "UTSO005";

const char x1_sndUTSO004Text[8] = "UTSO004";

const char x1_sndUTSO003Text[8] = "UTSO003";

const char x1_sndUTSO002Text[8] = "UTSO002";

const char x1_sndUTSO001Text[8] = "UTSO001";

const char x1_sndUTRO007Text[8] = "UTRO007";

const char x1_sndUTRO006Text[8] = "UTRO006";

const char x1_sndUTRO005Text[8] = "UTRO005";

const char x1_sndUTRO004Text[8] = "UTRO004";

const char x1_sndUTRO003Text[8] = "UTRO003";

const char x1_sndUTRO002Text[8] = "UTRO002";

const char x1_sndUTRO001Text[8] = "UTRO001";

const char x1_sndUTRE005Text[8] = "UTRE005";

const char x1_sndUTRE004Text[8] = "UTRE004";

const char x1_sndUTRE003Text[8] = "UTRE003";

const char x1_sndUTRE002Text[8] = "UTRE002";

const char x1_sndUTMA013Text[8] = "UTMA013";

const char x1_sndUTMA012Text[8] = "UTMA012";

const char x1_sndUTMA011Text[8] = "UTMA011";

const char x1_sndUTMA009Text[8] = "UTMA009";

const char x1_sndUTMA008Text[8] = "UTMA008";

const char x1_sndUTMA007Text[8] = "UTMA007";

const char x1_sndUTMA006Text[8] = "UTMA006";

const char x1_sndUTMA005Text[8] = "UTMA005";

const char x1_sndUTMA004Text[8] = "UTMA004";

const char x1_sndUTMA003Text[8] = "UTMA003";

const char x1_sndUTMA002Text[8] = "UTMA002";

const char x1_sndUTMA001Text[8] = "UTMA001";

const char x1_sndFESO004Text[8] = "FESO004";

const char x1_sndFESO003Text[8] = "FESO003";

const char x1_sndFESO002Text[8] = "FESO002";

const char x1_sndFESO001Text[8] = "FESO001";

const char x1_sndFERO001Text[8] = "FERO001";

const char x1_sndFERE002Text[8] = "FERE002";

const char x1_sndFERE001Text[8] = "FERE001";

const char x1_sndFEMA005Text[8] = "FEMA005";

const char x1_sndFEMA002Text[8] = "FEMA002";

const char x1_sndFEMA001Text[8] = "FEMA001";

const char x1_sndGUNO114Text[8] = "GUNO114";

const char x1_sndGUNO103Text[8] = "GUNO103";

const char x1_sndGUNO102Text[8] = "GUNO102";

const char x1_sndGUNO101Text[8] = "GUNO101";

const char x1_sndGUNO025Text[8] = "GUNO025";

const char x1_sndGUNO024Text[8] = "GUNO024";

const char x1_sndGUNO023Text[8] = "GUNO023";

const char x1_sndGUNO022Text[8] = "GUNO022";

const char x1_sndGUNO021Text[8] = "GUNO021";

const char x1_sndGUNO020Text[8] = "GUNO020";

const char x1_sndGUNO019Text[8] = "GUNO019";

const char x1_sndGUNO018Text[8] = "GUNO018";

const char x1_sndGUNO017Text[8] = "GUNO017";

const char x1_sndGUNO016Text[8] = "GUNO016";

const char x1_sndGUNO015Text[8] = "GUNO015";

const char x1_sndGUNO014Text[8] = "GUNO014";

const char x1_sndGUNO013Text[8] = "GUNO013";

const char x1_sndGUNO012Text[8] = "GUNO012";

const char x1_sndGUNO011Text[8] = "GUNO011";

const char x1_sndGUNO010Text[8] = "GUNO010";

const char x1_sndGUNO009Text[8] = "GUNO009";

const char x1_sndGUNO008Text[8] = "GUNO008";

const char x1_sndGUNO007Text[8] = "GUNO007";

const char x1_sndGUNO006Text[8] = "GUNO006";

const char x1_sndGUNO005Text[8] = "GUNO005";

const char x1_sndGUNO004Text[8] = "GUNO004";

const char x1_sndGUNO003Text[8] = "GUNO003";

const char x1_sndGUNO002Text[8] = "GUNO002";

const char x1_sndGUNO001Text[8] = "GUNO001";

const char x1_sndCVText[8] = "_CV";

const char x1_sndWP6Text[8] = "_WP6";

const char x1_sndWP5Text[8] = "_WP5";

const char x1_sndWP4Text[8] = "_WP4";

const char x1_sndWP3Text[8] = "_WP3";

const char x1_sndWP2Text[8] = "_WP2";

const char x1_sndWP1Text[8] = "_WP1";

const char x1_sndSP8Text[8] = "_SP8";

const char x1_sndSP7Text[8] = "_SP7";

const char x1_sndSP6Text[8] = "_SP6";

const char x1_sndSP5Text[8] = "_SP5";

const char x1_sndSP4Text[8] = "_SP4";

const char x1_sndSP3Text[8] = "_SP3";

const char x1_sndSP2Text[8] = "_SP2";

const char x1_sndSP1Text[8] = "_SP1";

const char x1_sndAT56Text[8] = "_AT5_6";

const char x1_sndAT34Text[8] = "_AT3_4";

const char x1_sndAT2Text[8] = "_AT2";

const char x1_sndAT1Text[8] = "_AT1";

const char x1_sndDMText[8] = "_DM";

const char x1_sndMVText[8] = "_MV";

const char x1_sndJpText[8] = "";

const char x1_sndDText[8] = "D";

const char x1_sndMText[8] = "M";

const char x1_sndJrBstText[8] = "jr_bst";

const char x1_sndMoBstText[8] = "mo_bst";

const char x1_sndZ8BstText[8] = "z8_bst";

const char x1_sndSoBstText[8] = "so_bst";

const char x1_sndKmBstText[8] = "km_bst";

const char x1_sndCsBstText[8] = "cs_bst";

const char x1_sndJrBedText[8] = "jr_bed";

const char x1_sndMoBedText[8] = "mo_bed";

const char x1_sndZ8BedText[8] = "z8_bed";

const char x1_sndSoBedText[8] = "so_bed";

const char x1_sndKmBedText[8] = "km_bed";

const char x1_sndCsBedText[16] = "cs_bed";
