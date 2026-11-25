/*
 * OV12 original TU 27: 0x00a1c7d8..0x00a1e618 (20 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_simple_db.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/rg_weapon_db.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_actor_charid.h"
#include "ov12/rg_actor_motid.h"
#include "ov12/rg_error.h"
#include "ov12/rg_shot_db.h"
#include "ov12/rg_weapon.h"

/* Lengths of the "???-??-???" equip mark string _ReadEquipBitMask parses. */
#define RG_EQUIP_MARK_LEN 10

/* Weapon database sound volumes run from 0 to RG_WEAPON_VOLUME_MAX; the file stores them as 0..1. */
#define RG_WEAPON_VOLUME_SCALE 128.0f

/* Weapon database capacity: entries, and bytes per entry. */
#define RG_WEAPON_DB_ENTRIES 48
#define RG_WEAPON_DB_ENTRY_SIZE 16

extern float dptofp(double value);

/* Declared here: the read-only strings defined between the functions below. */
extern const char x1_weaponDbAssertDbNotNil[];
extern const char x1_weaponDbSourcePath[];
extern const char x1_weaponDbLeftKeyword[];
extern const char x1_weaponDbRightKeyword[];
extern const char x1_weaponDbBackKeyword[];
extern const char x1_weaponDbUnknownEquipTypeFormat[];
extern const char x1_weaponDbNotOrXMarkerFormat[];
extern const char x1_weaponDbBadEquipMaskFormat[];
extern const char x1_weaponDbBadEquipMaskLayoutFormat[];
extern const char x1_weaponDbAssertReaderNotNil[];
extern const char x1_weaponDbBusyKeyword[];
extern const char x1_weaponDbDamageKeyword[];
extern const char x1_weaponDbHitEffectKeyword[];
extern const char x1_weaponDbAssertDataBaseNameNotNil[];
extern const char x1_weaponDbShotTypeKeyword[];
extern const char x1_weaponDbAttackTypeKeyword[];
extern const char x1_weaponDbShieldTypeKeyword[];
extern const char x1_weaponDbEnergyTypeKeyword[];
extern const char x1_weaponDbUnarmedTypeKeyword[];
extern const char x1_weaponDbUnknownKeywordFormat[];
/* Declared here: the strings and tables of this TU's read-only data window. */
extern const char x1_weaponDbContinueKeyword[];             /* "cont" */
extern const char x1_weaponDbEndMarkerKeyword[];            /* "." */
extern const char x1_weaponDbNotLockKeyword[];              /* "notlock" */
extern const char x1_weaponDbFullMotionKeyword[];           /* "full-mot" */
extern const char x1_weaponDbFullMotionAttackErrorText[];   /* "'full-mot' cannot spec to AttackWeapon" */
extern const char x1_weaponDbFullMotionShieldErrorText[];   /* "'full-mot' cannot spec to ShieldWeapon" */
extern const char x1_weaponDbFullMotionUnarmedErrorText[];  /* "'full-mot' cannot spec to UnArmedWeapon" */
extern const char x1_weaponDbNotAdvanceKeyword[];           /* "not-adv" */
extern const char x1_weaponDbAdvanceKeyword[];              /* "adv" */
extern const char x1_weaponDbNoRobotMotionKeyword[];        /* "no-robmot" */
extern const char x1_weaponDbTargetSuffixKeyword[];         /* "target" */
extern const char x1_weaponDbNotPrefixKeyword[];            /* "not" */
extern const char x1_weaponDbAfterKeyword[];                /* "aft" */
extern const char x1_weaponDbWithKeyword[];                 /* "wth" */
extern const char x1_weaponDbUnknownTargetKeywordFormat[];  /* "unknown keyword '%s-target'..." */
extern const char x1_weaponDbContinueErrorFormat[];         /* "'%s' is error in 'cont'" */
extern const char x1_weaponDbNumKeyword[];                  /* "num" */
extern const char x1_weaponDbEnergyKeyword[];               /* "energy" */
extern const char x1_weaponDbHardnessKeyword[];             /* "hardness" */
extern const char x1_weaponDbInfiniteKeyword[];             /* "inf" */
extern const char x1_weaponDbLockRangeKeyword[];            /* "lock-range" */
extern const char x1_weaponDbIgnoredLockRangeText[];        /* "ignored 'lock-range'" */
extern const char x1_weaponDbLockKeyword[];                 /* "lock" */
extern const char x1_weaponDbShotKeyword[];                 /* "shot" */
extern const char x1_weaponDbUnknownShotFormat[];           /* "unknown shot '%s'" */
extern const char x1_weaponDbMotionKeyword[];               /* "mot" */
extern const char x1_weaponDbMotionAllKeyword[];            /* "mot-all" */
extern const char x1_weaponDbAssertOpenParen[];             /* "szStr[0] == '('" */
extern const char x1_weaponDbDefaultKeyword[];              /* "def" */
extern const char x1_weaponDbSelfMotionKeyword[];           /* "selfmot" */
extern const char x1_weaponDbSelfMotionAllKeyword[];        /* "selfmot-all" */
extern const char x1_weaponDbBaseMotionKeyword[];           /* "basemot" */
extern const char x1_weaponDbBaseMotionAllKeyword[];        /* "basemot-all" */
extern const char x1_weaponDbModelKeyword[];                /* "model" */
extern const short x1_weaponDbRobotModelDirectory[];        /* "data\weapon\robo\" */
extern const char x1_weaponDbModelAllKeyword[];             /* "modelall" */
extern const char x1_weaponDbUseKeyword[];                  /* "use" */
extern const char x1_weaponDbUnknownCharNameFormat[];       /* "unknown char name '%s'" */
extern const char x1_weaponDbEquipKeyword[];                /* "equip" */
extern const char x1_weaponDbOccupyKeyword[];               /* "occupy" */
extern const char x1_weaponDbFakeKeyword[];                 /* "fake" */
extern const char x1_weaponDbMassKeyword[];                 /* "mass" */
extern const char x1_weaponDbWeightKeyword[];               /* "weight" */
extern const char x1_weaponDbNameKeyword[];                 /* "name" */
extern const char x1_weaponDbVerticalDirectionKeyword[];    /* "v-dir" */
extern const char x1_weaponDbHorizontalDirectionKeyword[];  /* "h-dir" */
extern const char x1_weaponDbHitSoundKeyword[];             /* "hitsnd" */
extern const char x1_weaponDbShotSoundKeyword[];            /* "shotsnd" */
extern const char x1_weaponDbBackgroundSoundKeyword[];      /* "bgsnd" */
extern const char x1_weaponDbLifeSoundKeyword[];            /* "lifesnd" */
extern const char x1_weaponDbVoiceHitSoundKeyword[];        /* "vhitsnd" */
extern const char x1_weaponDbVoiceShotSoundKeyword[];       /* "vshotsnd" */
extern const char x1_weaponDbVoiceBackgroundSoundKeyword[]; /* "vbgsnd" */
extern const char x1_weaponDbVoiceLifeSoundKeyword[];       /* "vlifesnd" */
extern const char x1_weaponDbFirstWeaponArmKeyword[];       /* "1wa" */
extern const char x1_weaponDbSecondWeaponArmKeyword[];      /* "2wa" */
extern const char x1_weaponDbThirdWeaponArmKeyword[];       /* "3wa" */
extern const char x1_weaponDbDefaultArmKeyword[];           /* "default" */
extern const char x1_weaponDbShotPointKeyword[];            /* "shot-pnt" */
extern const char x1_weaponDbAssertShotPointCountInRange[]; /* "pEss->m_uShotPntNum <= RG_WEAPON_SHOTPNT_MAX" */
extern const char x1_weaponDbAssertDataIndexInRange[];      /* "0 <= uDatIdx && uDatIdx < 8" */
static int s_aeJntTbl_0[8];

static void _EntryTemporaries(RgSimpleDB *database);
static int _ReadCommon(void *pEss, RgReadText *pReader, char *pszToken);

static void _EntryTemporaries(RgSimpleDB *database) {}

/*
 * Copies at most nSize bytes from pszSrc into pszDest, then always writes a
 * NUL at pszDest[nSize - 1] (a memcpy followed by a single sb $0,-1(dest)):
 * the destination is terminated even when the source is not, unlike a plain
 * memcpy.
 */
static void _copy_str_n(char *pszDest, const char *pszSrc, u32 nSize) {
    memcpy(pszDest, pszSrc, nSize);
    pszDest[nSize - 1] = 0;
}

static void _WrapperDestruct(void *database) {
    x1_DisposeRgSimpleDB(database);
}

/* Returns the weapon database singleton, creating and registering it on first use. */
RgSimpleDB *x1_InstanceOfRgWeaponDB(void) {
    RgSimpleDB *database = x1_RgSingletonIDGet(2);

    if (database == 0) {
        database = x1_CreateRgSimpleDB(RG_WEAPON_DB_ENTRIES, RG_WEAPON_DB_ENTRY_SIZE);
        _EntryTemporaries(database);
        x1_RgSingletonIDEntry(2, database, _WrapperDestruct);
    }
    return database;
}

const char x1_weaponDbAssertDbNotNil[] = "pDB != NIL";

const char x1_weaponDbSourcePath[] = "../rg_weapon_db.euc.c";

const char x1_weaponDbLeftKeyword[] = "left";

const char x1_weaponDbRightKeyword[] = "right";

const char x1_weaponDbBackKeyword[] = "back";

const char x1_weaponDbUnknownEquipTypeFormat[] = "unknown equip type '%s'";

const char x1_weaponDbNotOrXMarkerFormat[] = "'%c' is not 'o' or 'x'";

const char x1_weaponDbBadEquipMaskFormat[] = "'%s' is not '???-??-???'";

const char x1_weaponDbBadEquipMaskLayoutFormat[] = "'%s' is not '???-??-???' format";

void x1_RgWeaponDBClear(RgSimpleDB *pDB) {
    if (pDB == 0) {
        x1_assert_prog(x1_weaponDbAssertDbNotNil, x1_weaponDbSourcePath, 85);
    }
    x1_RgSimpleDBClear(pDB);
    _EntryTemporaries(pDB);
}

/* Returns the essence stored under pszName, or 0 when the name is empty or unknown. */
void *x1_RgWeaponDBGetEssence(RgSimpleDB *pDB, const char *pszName) {
    int nDataID;

    if ((pszName == 0) || (strlen(pszName) == 0)) {
        return 0;
    }
    nDataID = x1_RgSimpleDBFind(pDB, pszName);
    if (nDataID >= 0) {
        return x1_RgSimpleDBGet(pDB, nDataID);
    }
    return 0;
}

int x1_RgWeaponDBGetSize(RgSimpleDB *pDB) {
    if (pDB == 0) {
        x1_assert_prog(x1_weaponDbAssertDbNotNil, x1_weaponDbSourcePath, 113);
    }
    return x1_RgSimpleDBSize(pDB);
}

void *x1_RgWeaponDBGetIndex(RgSimpleDB *pDB, int nDataID) {
    if (pDB == 0) {
        x1_assert_prog(x1_weaponDbAssertDbNotNil, x1_weaponDbSourcePath, 121);
    }
    return x1_RgSimpleDBGet(pDB, nDataID);
}

/* Reads a left, right or back equip type. An unknown name raises an error and gives -1. */
static int _ReadEquipType(RgReadText *pReader) {
    char szToken[0x80];
    int result;

    x1_RgReadTextGetString(pReader, szToken);
    result = strcasecmp(szToken, x1_weaponDbLeftKeyword);
    if (result != 0) {
        if (strcasecmp(szToken, x1_weaponDbRightKeyword) == 0) {
            return RG_EQUIP_TYPE_RIGHT;
        }
        if (strcasecmp(szToken, x1_weaponDbBackKeyword) == 0) {
            return RG_EQUIP_TYPE_BACK;
        }
        x1_RgError(x1_weaponDbUnknownEquipTypeFormat, x1_weaponDbSourcePath, 0x8C, szToken);
        result = -1;
        return result;
    }
    return result;
}

/*
 * Maps an equip mark character: 'o' gives 1, 'm' gives 2 and 'x' gives 0. Any other
 * character raises an error and gives 0.
 */
static int _IsOnChar(char marker) {
    if (marker == 'o') {
        return 1;
    }
    if (marker == 'm') {
        return 2;
    }
    if (marker == 'x') {
        return 0;
    }
    x1_RgError(x1_weaponDbNotOrXMarkerFormat, x1_weaponDbSourcePath, 157, marker);
    return 0;
}

/*
 * Reads a 10-character equip mark string in the form ???-??-??? into a bit mask and
 * returns the index of its 'm' mark, or -1 when there is none.
 */
static int _ReadEquipBitMask(RgReadText *pReader, unsigned int *pMask) {
    char szToken[0x80];
    unsigned int mask;
    int equipmentType = -1;

    x1_RgReadTextGetString(pReader, szToken);
    if (strlen(szToken) != RG_EQUIP_MARK_LEN) {
        x1_RgError(x1_weaponDbBadEquipMaskFormat, x1_weaponDbSourcePath, 169, szToken);
    }
    if (szToken[3] != '-') {
        x1_RgError(x1_weaponDbBadEquipMaskLayoutFormat, x1_weaponDbSourcePath, 170, szToken);
    }
    if (szToken[6] != '-') {
        x1_RgError(x1_weaponDbBadEquipMaskLayoutFormat, x1_weaponDbSourcePath, 171, szToken);
    }

    mask = 0;
    if (_IsOnChar(szToken[0]) != 0)
        mask |= 0x01;
    if (_IsOnChar(szToken[1]) != 0)
        mask |= 0x02;
    if (_IsOnChar(szToken[2]) != 0)
        mask |= 0x04;
    if (_IsOnChar(szToken[9]) != 0)
        mask |= 0x08;
    if (_IsOnChar(szToken[8]) != 0)
        mask |= 0x10;
    if (_IsOnChar(szToken[7]) != 0)
        mask |= 0x20;
    if (_IsOnChar(szToken[4]) != 0)
        mask |= 0x40;
    if (_IsOnChar(szToken[5]) != 0)
        mask |= 0x80;

    if (_IsOnChar(szToken[0]) == 2)
        equipmentType = 0;
    if (_IsOnChar(szToken[1]) == 2)
        equipmentType = 1;
    if (_IsOnChar(szToken[2]) == 2)
        equipmentType = 2;
    if (_IsOnChar(szToken[9]) == 2)
        equipmentType = 3;
    if (_IsOnChar(szToken[8]) == 2)
        equipmentType = 4;
    if (_IsOnChar(szToken[7]) == 2)
        equipmentType = 5;
    if (_IsOnChar(szToken[4]) == 2)
        equipmentType = 6;
    if (_IsOnChar(szToken[5]) == 2)
        equipmentType = 7;

    if (equipmentType != -1) {
        mask |= 1u << equipmentType;
    }
    *pMask = mask;
    return equipmentType;
}

/* Sets the three motion IDs of every character in motionTable. */
static void _SetAllCharMotion(int motionTable[][RG_EQUIP_TYPE_NUM], int motion0, int motion1, int motion2) {
    unsigned int i;

    for (i = 0; i < RG_ACTOR_CHAR_ROBNUM; i++) {
        motionTable[i][0] = motion0;
        motionTable[i][1] = motion1;
        motionTable[i][2] = motion2;
    }
}

static inline int _Clamp(int value, int low, int high) {
    if (value < low) {
        return low;
    }
    return high < value ? high : value;
}

/*
 * Applies a keyword shared by all weapon kinds to pWeapon, reading its arguments from
 * pReader. Returns 1 when the keyword was handled and 0 otherwise.
 */
static int _ReadCommon(void *pEss, RgReadText *pReader, char *pszToken) {
    RgWeaponEssence *pWeapon;
    char szToken[0x80];
    char szName[0x40];
    unsigned int equipMask;
    unsigned int occupyMask;
    int equipmentType;
    int mountType;
    unsigned int i;
    int volume;
    char firstChar;
    int level;
    pWeapon = (RgWeaponEssence *)pEss;

    /* A cont block sets flags and targets until its end marker. */
    if (strcasecmp(pszToken, x1_weaponDbContinueKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        while (strcasecmp(szToken, x1_weaponDbEndMarkerKeyword) != 0) {
            if (strcasecmp(szToken, x1_weaponDbNotLockKeyword) == 0) {
                pWeapon->controlFlags &= ~RG_WEAPON_CONTROL_LOCKON;
                pWeapon->controlFlags &= ~RG_WEAPON_CONTROL_TARGET_MASK;
                pWeapon->controlFlags |= RG_WEAPON_CONTROL_TARGET_WTH;
            } else if (strcasecmp(szToken, x1_weaponDbFullMotionKeyword) == 0) {
                if ((pWeapon->controlFlags & RG_WEAPON_CONTROL_KIND_MASK) == RG_WEAPON_CONTROL_KIND_ATTACK) {
                    x1_RgError(x1_weaponDbFullMotionAttackErrorText, x1_weaponDbSourcePath, 224);
                } else if ((pWeapon->controlFlags & RG_WEAPON_CONTROL_KIND_MASK) == RG_WEAPON_CONTROL_KIND_SHIELD) {
                    x1_RgError(x1_weaponDbFullMotionShieldErrorText, x1_weaponDbSourcePath, 226);
                } else if ((pWeapon->controlFlags & RG_WEAPON_CONTROL_KIND_MASK) == RG_WEAPON_CONTROL_KIND_UNARMED) {
                    x1_RgError(x1_weaponDbFullMotionUnarmedErrorText, x1_weaponDbSourcePath, 228);
                } else {
                    pWeapon->controlFlags =
                        (pWeapon->controlFlags & ~RG_WEAPON_CONTROL_KIND_MASK) | RG_WEAPON_CONTROL_KIND_FULL_MOT;
                }
            } else if (strcasecmp(szToken, x1_weaponDbNotAdvanceKeyword) == 0) {
                pWeapon->controlFlags &= ~RG_WEAPON_CONTROL_ADV;
            } else if (strcasecmp(szToken, x1_weaponDbAdvanceKeyword) == 0) {
                pWeapon->controlFlags |= RG_WEAPON_CONTROL_ADV;
            } else if (strcasecmp(szToken, x1_weaponDbNoRobotMotionKeyword) == 0) {
                pWeapon->controlFlags |= RG_WEAPON_CONTROL_NO_ROBMOT;
            } else if (strcasecmp(szToken + 4, x1_weaponDbTargetSuffixKeyword) == 0) {
                pWeapon->controlFlags &= ~RG_WEAPON_CONTROL_TARGET_MASK;
                szToken[3] = 0;
                if (strcasecmp(szToken, x1_weaponDbNotPrefixKeyword) != 0) {
                    if (strcasecmp(szToken, x1_weaponDbAfterKeyword) == 0) {
                        pWeapon->controlFlags |= RG_WEAPON_CONTROL_TARGET_AFT;
                    } else if (strcasecmp(szToken, x1_weaponDbWithKeyword) == 0) {
                        pWeapon->controlFlags |= RG_WEAPON_CONTROL_TARGET_WTH;
                    } else {
                        x1_RgError(x1_weaponDbUnknownTargetKeywordFormat, x1_weaponDbSourcePath, 256);
                    }
                }
            } else {
                x1_RgError(x1_weaponDbContinueErrorFormat, x1_weaponDbSourcePath, 260, szToken);
            }
            x1_RgReadTextGetString(pReader, szToken);
        }
        return 1;
    }

    /* Capacity keywords: a number, or the infinite marker. */
    if (strcasecmp(pszToken, x1_weaponDbNumKeyword) == 0 || strcasecmp(pszToken, x1_weaponDbEnergyKeyword) == 0 ||
        strcasecmp(pszToken, x1_weaponDbHardnessKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szName);
        if (strcasecmp(szName, x1_weaponDbInfiniteKeyword) == 0) {
            pWeapon->capacity = 1.0e8f;
        } else {
            pWeapon->capacity = dptofp(ZGS_DOUBLE(atof(szName)));
        }
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbLockRangeKeyword) == 0) {
        x1_RgReadTextGetFloat(pReader);
        x1_RgWarn(x1_weaponDbIgnoredLockRangeText, x1_weaponDbSourcePath, 282);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbLockKeyword) == 0) {
        pWeapon->lockOnAngleMin = x1_RgReadTextGetFloat(pReader) * XRG_PI / 180.0f;
        pWeapon->lockOnAngleMax = x1_RgReadTextGetFloat(pReader) * XRG_PI / 180.0f;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbShotKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        pWeapon->shotEssence = x1_RgShotDBGetEssence(x1_InstanceOfRgShotDB(), szToken);
        if (pWeapon->shotEssence == 0) {
            x1_RgError(x1_weaponDbUnknownShotFormat, x1_weaponDbSourcePath, 294, szToken);
        }
        return 1;
    }

    /* Motion keywords: mot fills the shot table, selfmot the start table and basemot the end table. */
    if (strcasecmp(pszToken, x1_weaponDbMotionKeyword) == 0) {
        int motion0;
        int motion1;
        int motion2;

        x1_RgReadTextGetString(pReader, szToken);
        motion0 = x1_RgActorMotIDGetFromName(szToken);
        x1_RgReadTextGetString(pReader, szToken);
        motion1 = x1_RgActorMotIDGetFromName(szToken);
        x1_RgReadTextGetString(pReader, szToken);
        motion2 = x1_RgActorMotIDGetFromName(szToken);
        _SetAllCharMotion(pWeapon->shotMotionTable, motion0, motion1, motion2);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbMotionAllKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (szToken[0] != '(') {
            x1_assert_prog(x1_weaponDbAssertOpenParen, x1_weaponDbSourcePath, 307);
        }
        x1_RgReadTextGetString(pReader, szToken);
        while (szToken[0] != ')') {
            int motion0;
            int motion1;
            int motion2;
            int charID;

            if (strcasecmp(szToken, x1_weaponDbDefaultKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                motion0 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion1 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion2 = x1_RgActorMotIDGetFromName(szToken);
                _SetAllCharMotion(pWeapon->shotMotionTable, motion0, motion1, motion2);
            } else {
                charID = x1_RgActorNameToCharID(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion0 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion1 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion2 = x1_RgActorMotIDGetFromName(szToken);
                pWeapon->shotMotionTable[charID][0] = motion0;
                pWeapon->shotMotionTable[charID][1] = motion1;
                pWeapon->shotMotionTable[charID][2] = motion2;
            }
            x1_RgReadTextGetString(pReader, szToken);
        }
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbSelfMotionKeyword) == 0) {
        int motion0;
        int motion1;
        int motion2;

        x1_RgReadTextGetString(pReader, szToken);
        motion0 = x1_RgActorMotIDGetFromName(szToken);
        x1_RgReadTextGetString(pReader, szToken);
        motion1 = x1_RgActorMotIDGetFromName(szToken);
        x1_RgReadTextGetString(pReader, szToken);
        motion2 = x1_RgActorMotIDGetFromName(szToken);
        _SetAllCharMotion(pWeapon->shotStartMotionTable, motion0, motion1, motion2);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbSelfMotionAllKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (szToken[0] != '(') {
            x1_assert_prog(x1_weaponDbAssertOpenParen, x1_weaponDbSourcePath, 339);
        }
        x1_RgReadTextGetString(pReader, szToken);
        while (szToken[0] != ')') {
            int motion0;
            int motion1;
            int motion2;
            int charID;

            if (strcasecmp(szToken, x1_weaponDbDefaultKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                motion0 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion1 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion2 = x1_RgActorMotIDGetFromName(szToken);
                _SetAllCharMotion(pWeapon->shotStartMotionTable, motion0, motion1, motion2);
            } else {
                charID = x1_RgActorNameToCharID(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion0 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion1 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion2 = x1_RgActorMotIDGetFromName(szToken);
                pWeapon->shotStartMotionTable[charID][0] = motion0;
                pWeapon->shotStartMotionTable[charID][1] = motion1;
                pWeapon->shotStartMotionTable[charID][2] = motion2;
            }
            x1_RgReadTextGetString(pReader, szToken);
        }
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbBaseMotionKeyword) == 0) {
        int motion0;
        int motion1;
        int motion2;

        x1_RgReadTextGetString(pReader, szToken);
        motion0 = x1_RgActorMotIDGetFromName(szToken);
        x1_RgReadTextGetString(pReader, szToken);
        motion1 = x1_RgActorMotIDGetFromName(szToken);
        x1_RgReadTextGetString(pReader, szToken);
        motion2 = x1_RgActorMotIDGetFromName(szToken);
        _SetAllCharMotion(pWeapon->shotEndMotionTable, motion0, motion1, motion2);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbBaseMotionAllKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (szToken[0] != '(') {
            x1_assert_prog(x1_weaponDbAssertOpenParen, x1_weaponDbSourcePath, 371);
        }
        x1_RgReadTextGetString(pReader, szToken);
        while (szToken[0] != ')') {
            int motion0;
            int motion1;
            int motion2;
            int charID;

            if (strcasecmp(szToken, x1_weaponDbDefaultKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                motion0 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion1 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion2 = x1_RgActorMotIDGetFromName(szToken);
                _SetAllCharMotion(pWeapon->shotEndMotionTable, motion0, motion1, motion2);
            } else {
                charID = x1_RgActorNameToCharID(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion0 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion1 = x1_RgActorMotIDGetFromName(szToken);
                x1_RgReadTextGetString(pReader, szToken);
                motion2 = x1_RgActorMotIDGetFromName(szToken);
                pWeapon->shotEndMotionTable[charID][0] = motion0;
                pWeapon->shotEndMotionTable[charID][1] = motion1;
                pWeapon->shotEndMotionTable[charID][2] = motion2;
            }
            x1_RgReadTextGetString(pReader, szToken);
        }
        return 1;
    }

    /* Model keywords: the file name is appended to the robot model directory. */
    if (strcasecmp(pszToken, x1_weaponDbModelKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        for (i = 0; i < 3; i++) {
            pWeapon->actorSpec[i].actorID = RG_ACTOR_CHAR_ROBNUM;
            __builtin_memcpy(pWeapon->actorSpec[i].fileName, x1_weaponDbRobotModelDirectory, 18);
            strcat(pWeapon->actorSpec[i].fileName, szToken);
        }
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbModelAllKeyword) == 0) {
        for (i = 0; i < 3; i++) {
            x1_RgReadTextGetString(pReader, szToken);
            pWeapon->actorSpec[i].actorID = RG_ACTOR_CHAR_ROBNUM;
            __builtin_memcpy(pWeapon->actorSpec[i].fileName, x1_weaponDbRobotModelDirectory, 18);
            strcat(pWeapon->actorSpec[i].fileName, szToken);
        }
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbUseKeyword) == 0) {
        int charID;

        pWeapon->useMask = 0;
        x1_RgReadTextGetString(pReader, szToken);
        while (strcasecmp(szToken, x1_weaponDbEndMarkerKeyword) != 0) {
            charID = x1_RgActorNameToCharID(szToken);
            if (charID == -1) {
                x1_RgError(x1_weaponDbUnknownCharNameFormat, x1_weaponDbSourcePath, 426, szToken);
            }
            pWeapon->useMask |= 1 << charID;
            x1_RgReadTextGetString(pReader, szToken);
        }
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbEquipKeyword) == 0) {
        _ReadEquipBitMask(pReader, &equipMask);
        x1_RgEquipSetDefault(&pWeapon->equip, equipMask);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbOccupyKeyword) == 0) {
        equipmentType = _ReadEquipType(pReader);
        occupyMask = 0;
        mountType = _ReadEquipBitMask(pReader, &occupyMask);
        x1_RgEquipAddMount(&pWeapon->equip, equipmentType, mountType, occupyMask);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbFakeKeyword) == 0) {
        pWeapon->equip.activeMount = 1;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbMassKeyword) == 0 || strcasecmp(pszToken, x1_weaponDbWeightKeyword) == 0) {
        pWeapon->mass = x1_RgReadTextGetFloat(pReader);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbNameKeyword) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        _copy_str_n(pWeapon->displayName, szToken, 48);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbVerticalDirectionKeyword) == 0) {
        pWeapon->shotPitch = -x1_RgReadTextGetFloat(pReader) * XRG_PI / 180.0f;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbHorizontalDirectionKeyword) == 0) {
        pWeapon->shotYaw = -x1_RgReadTextGetFloat(pReader) * XRG_PI / 180.0f;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbHitSoundKeyword) == 0) {
        pWeapon->robotHitSound = x1_RgReadTextGetInt(pReader);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbShotSoundKeyword) == 0) {
        pWeapon->shotSound = x1_RgReadTextGetInt(pReader);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbBackgroundSoundKeyword) == 0) {
        pWeapon->bgHitSound = x1_RgReadTextGetInt(pReader);
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbLifeSoundKeyword) == 0) {
        pWeapon->lifeSound = x1_RgReadTextGetInt(pReader);
        return 1;
    }

    /* Voice keywords set a sound ID and a volume clamped to the maximum. */
    if (strcasecmp(pszToken, x1_weaponDbVoiceHitSoundKeyword) == 0) {
        pWeapon->robotHitSound = x1_RgReadTextGetInt(pReader);
        volume = (int)(x1_RgReadTextGetFloat(pReader) * RG_WEAPON_VOLUME_SCALE);
        level = _Clamp(volume, 0, RG_WEAPON_VOLUME_MAX);
        pWeapon->robotHitVolume = level;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbVoiceShotSoundKeyword) == 0) {
        pWeapon->shotSound = x1_RgReadTextGetInt(pReader);
        volume = (int)(x1_RgReadTextGetFloat(pReader) * RG_WEAPON_VOLUME_SCALE);
        level = _Clamp(volume, 0, RG_WEAPON_VOLUME_MAX);
        pWeapon->shotVolume = level;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbVoiceBackgroundSoundKeyword) == 0) {
        pWeapon->bgHitSound = x1_RgReadTextGetInt(pReader);
        volume = (int)(x1_RgReadTextGetFloat(pReader) * RG_WEAPON_VOLUME_SCALE);
        level = _Clamp(volume, 0, RG_WEAPON_VOLUME_MAX);
        pWeapon->bgHitVolume = level;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbVoiceLifeSoundKeyword) == 0) {
        pWeapon->lifeSound = x1_RgReadTextGetInt(pReader);
        volume = (int)(x1_RgReadTextGetFloat(pReader) * RG_WEAPON_VOLUME_SCALE);
        level = _Clamp(volume, 0, RG_WEAPON_VOLUME_MAX);
        pWeapon->lifeVolume = level;
        return 1;
    }

    /* Arm keywords set the event level, or mark the default weapon. */
    if (strcasecmp(pszToken, x1_weaponDbFirstWeaponArmKeyword) == 0) {
        pWeapon->eventLevel = 0;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbSecondWeaponArmKeyword) == 0) {
        pWeapon->eventLevel = 1;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbThirdWeaponArmKeyword) == 0) {
        pWeapon->eventLevel = 2;
        return 1;
    }

    if (strcasecmp(pszToken, x1_weaponDbDefaultArmKeyword) == 0) {
        pWeapon->isDefault = 1;
        return 1;
    }

    /* Each shot-point character '1' to '8' appends one entry to the shot point table. */
    if (strcasecmp(pszToken, x1_weaponDbShotPointKeyword) == 0) {
        unsigned char *pChar;
        unsigned int nextChar;
        unsigned int shotChar;
        int *pShotPntNum;
        unsigned int shotPnt;
        int tableIndex;

        pWeapon->shotPntNum = 0;
        x1_RgReadTextGetString(pReader, szToken);
        firstChar = szToken[0];
        pChar = (unsigned char *)szToken;
        shotChar = *pChar;
        if (firstChar != 0) {
            do {
                pShotPntNum = &pWeapon->shotPntNum;
                if ((unsigned int)(shotChar - '1') < 8) {
                    shotPnt = *pShotPntNum;
                    *pShotPntNum = shotPnt + 1;
                    tableIndex = (char)shotChar - '1';
                    if (!(shotPnt + 1 < 17)) {
                        x1_assert_prog(x1_weaponDbAssertShotPointCountInRange, x1_weaponDbSourcePath, 552);
                    }
                    if (!((unsigned int)tableIndex < 8)) {
                        x1_assert_prog(x1_weaponDbAssertDataIndexInRange, x1_weaponDbSourcePath, 553);
                    }
                    pWeapon->shotPnt[shotPnt] = s_aeJntTbl_0[tableIndex];
                }
                pChar++;
                nextChar = *pChar;
                shotChar = nextChar;
            } while (nextChar != 0);
        }
        return 1;
    }

    return 0;
}

const char x1_weaponDbAssertReaderNotNil[] = "pReader != NIL";

const char x1_weaponDbBusyKeyword[] = "busy";

/*
 * Allocates a shot-type essence and reads its keywords, including busy time, until the
 * input ends or an unknown keyword is reached.
 */
static RgWeaponShotEssence *_ReadShotType(RgReadText *pReader) {
    char szToken[0x80];
    RgWeaponShotEssence *pEss;

    if (pReader == 0) {
        x1_assert_prog(x1_weaponDbAssertReaderNotNil, x1_weaponDbSourcePath, 0x238);
    }
    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgWeaponShotEssence), x1_weaponDbSourcePath, 0x23A);
    x1_InitRgWeaponShotEssence(pEss);
    for (;;) {
        if (x1_RgReadTextIsEOF(pReader) == 0) {
            x1_RgReadTextGetString(pReader, szToken);
            if (_ReadCommon(pEss, pReader, szToken) == 0) {
                if (strcasecmp(szToken, x1_weaponDbBusyKeyword) == 0) {
                    pEss->busyTime = x1_RgReadTextGetFloat(pReader);
                    continue;
                } else {
                    x1_RgReadTextUnget(pReader, szToken);
                }
            } else {
                continue;
            }
        }
        break;
    }

    return pEss;
}

const char x1_weaponDbDamageKeyword[] = "damage";

const char x1_weaponDbHitEffectKeyword[] = "hiteff";

/*
 * Allocates an attack-type essence and reads its keywords, including damage and hit
 * effect, until the input ends or an unknown keyword is reached.
 */
static RgWeaponAttackEssence *_ReadAttackType(RgReadText *pReader) {
    char szToken[0x80];
    RgWeaponAttackEssence *pEss;

    if (pReader == 0) {
        x1_assert_prog(x1_weaponDbAssertReaderNotNil, x1_weaponDbSourcePath, 0x252);
    }
    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgWeaponAttackEssence), x1_weaponDbSourcePath, 0x254);
    x1_InitRgWeaponAttackEssence(pEss);
    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (_ReadCommon(pEss, pReader, szToken) == 0) {
            if (strcasecmp(szToken, x1_weaponDbDamageKeyword) == 0) {
                pEss->damage = x1_RgReadTextGetFloat(pReader);
                continue;
            } else {
                if (strcasecmp(szToken, x1_weaponDbHitEffectKeyword) == 0) {
                    x1_RgReadTextGetString(pReader, pEss->hitEffectName);
                    continue;
                }
                x1_RgReadTextUnget(pReader, szToken);
            }
            break;
        }
    }

    return pEss;
}

/*
 * Allocates an unarmed-type essence and reads its keywords, including damage and hit
 * effect, until the input ends or an unknown keyword is reached.
 */
static RgWeaponUnArmedEssence *_ReadUnArmedType(RgReadText *pReader) {
    char szToken[0x80];
    RgWeaponUnArmedEssence *pEss;

    if (pReader == 0) {
        x1_assert_prog(x1_weaponDbAssertReaderNotNil, x1_weaponDbSourcePath, 0x26F);
    }
    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgWeaponUnArmedEssence), x1_weaponDbSourcePath, 0x271);
    x1_InitRgWeaponUnArmedEssence(pEss);
    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (_ReadCommon(pEss, pReader, szToken) == 0) {
            if (strcasecmp(szToken, x1_weaponDbDamageKeyword) == 0) {
                pEss->damage = x1_RgReadTextGetFloat(pReader);
                continue;
            } else {
                if (strcasecmp(szToken, x1_weaponDbHitEffectKeyword) == 0) {
                    x1_RgReadTextGetString(pReader, pEss->hitEffectName);
                    continue;
                }
                x1_RgReadTextUnget(pReader, szToken);
            }
            break;
        }
    }

    return pEss;
}

/*
 * Allocates a shield-type essence and reads its keywords until the input ends or an
 * unknown keyword is reached.
 */
static RgWeaponShieldEssence *_ReadShieldType(RgReadText *pReader) {
    char szToken[0x80];
    RgWeaponShieldEssence *pEss;

    if (pReader == 0) {
        x1_assert_prog(x1_weaponDbAssertReaderNotNil, x1_weaponDbSourcePath, 0x28C);
    }
    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgWeaponShieldEssence), x1_weaponDbSourcePath, 0x28E);
    x1_InitRgWeaponShieldEssence(pEss);
    for (;;) {
        if (x1_RgReadTextIsEOF(pReader) == 0) {
            x1_RgReadTextGetString(pReader, szToken);
            if (_ReadCommon(pEss, pReader, szToken) == 0) {
                x1_RgReadTextUnget(pReader, szToken);
            } else {
                continue;
            }
        }
        break;
    }

    return pEss;
}

/*
 * Allocates an energy-type essence and reads its keywords, including shot energy and
 * temperature limits, until the input ends or an unknown keyword is reached.
 */
static RgWeaponEnergyEssence *_ReadEnergyType(RgReadText *pReader) {
    char szToken[0x80];
    RgWeaponEnergyEssence *pEss;

    if (pReader == 0) {
        x1_assert_prog(x1_weaponDbAssertReaderNotNil, x1_weaponDbSourcePath, 676);
    }
    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgWeaponEnergyEssence), x1_weaponDbSourcePath, 678);
    x1_InitRgWeaponEnergyEssence(pEss);
    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (_ReadCommon(pEss, pReader, szToken) == 0) {
            if (strcasecmp(szToken, "shot-energy") == 0) {
                pEss->shotEnergy = x1_RgReadTextGetFloat(pReader);
                continue;
            } else {
                if (strcasecmp(szToken, "up-temp") == 0) {
                    pEss->upTemp = x1_RgReadTextGetFloat(pReader);
                    continue;
                } else {
                    if (strcasecmp(szToken, "down-temp") == 0) {
                        pEss->downTemp = x1_RgReadTextGetFloat(pReader);
                        continue;
                    } else {
                        if (strcasecmp(szToken, "limit-temp") == 0) {
                            pEss->limitTemp = x1_RgReadTextGetFloat(pReader);
                            continue;
                        }
                        x1_RgReadTextUnget(pReader, szToken);
                        break;
                    }
                }
            }
        }
    }

    return pEss;
}

const char x1_weaponDbAssertDataBaseNameNotNil[] = "pszDataBase != NIL";

const char x1_weaponDbShotTypeKeyword[] = "shottype";

const char x1_weaponDbAttackTypeKeyword[] = "atktype";

const char x1_weaponDbShieldTypeKeyword[] = "sldtype";

const char x1_weaponDbEnergyTypeKeyword[] = "enetype";

const char x1_weaponDbUnarmedTypeKeyword[] = "sudetype";

const char x1_weaponDbUnknownKeywordFormat[32] = "%s : unknown keyword : %s";

/*
 * Reads the weapon data file pszDataBase and adds one essence per typed entry to pDB
 * under its name. An unknown keyword raises an error.
 */
void x1_RgWeaponDBRead(RgSimpleDB *pDB, const char *pszDataBase) {
    char szToken[0x100];
    RgReadText *pReader;
    RgWeaponEssence *pEntry;

    if (pDB == 0) {
        x1_assert_prog(x1_weaponDbAssertDbNotNil, x1_weaponDbSourcePath, 709);
    }
    if (pszDataBase == 0) {
        x1_assert_prog(x1_weaponDbAssertDataBaseNameNotNil, x1_weaponDbSourcePath, 710);
    }

    pReader = x1_CreateRgReadText(pszDataBase);
    if (pReader != 0) {
        while (x1_RgReadTextIsEOF(pReader) == 0) {
            pEntry = 0;
            x1_RgReadTextGetString(pReader, szToken);

            if (strcasecmp(szToken, x1_weaponDbShotTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = &_ReadShotType(pReader)->common;
            } else if (strcasecmp(szToken, x1_weaponDbAttackTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = &_ReadAttackType(pReader)->common;
            } else if (strcasecmp(szToken, x1_weaponDbShieldTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = &_ReadShieldType(pReader)->common;
            } else if (strcasecmp(szToken, x1_weaponDbEnergyTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = &_ReadEnergyType(pReader)->common;
            } else if (strcasecmp(szToken, x1_weaponDbUnarmedTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = &_ReadUnArmedType(pReader)->common;
            } else {
                x1_RgError(x1_weaponDbUnknownKeywordFormat, x1_weaponDbSourcePath, 746, pszDataBase, szToken);
            }

            if (pEntry != 0) {
                x1_RgSimpleDBEntry(pDB, pEntry, szToken);
                strcpy(pEntry->databaseName, szToken);
                if (strlen(pEntry->displayName) == 0) {
                    _copy_str_n(pEntry->displayName, szToken, 48);
                }
            }
        }
        x1_DisposeRgReadText(pReader);
    }
}

void x1_RgWeaponDBDump(RgSimpleDB *pDB) {
    x1_RgSimpleDBDump(pDB);
}

static int s_aeJntTbl_0[8] = {8, 9, 10, 11, 12, 13, 14, 15};

const char x1_weaponDbContinueKeyword[8] = "cont";

const char x1_weaponDbEndMarkerKeyword[8] = ".";

const char x1_weaponDbNotLockKeyword[8] = "notlock";

const char x1_weaponDbFullMotionKeyword[16] = "full-mot";

const char x1_weaponDbFullMotionAttackErrorText[40] = "'full-mot' cannot spec to AttackWeapon";

const char x1_weaponDbFullMotionShieldErrorText[40] = "'full-mot' cannot spec to ShieldWeapon";

const char x1_weaponDbFullMotionUnarmedErrorText[40] = "'full-mot' cannot spec to UnArmedWeapon";

const char x1_weaponDbNotAdvanceKeyword[8] = "not-adv";

const char x1_weaponDbAdvanceKeyword[8] = "adv";

const char x1_weaponDbNoRobotMotionKeyword[16] = "no-robmot";

const char x1_weaponDbTargetSuffixKeyword[8] = "target";

const char x1_weaponDbNotPrefixKeyword[8] = "not";

const char x1_weaponDbAfterKeyword[8] = "aft";

const char x1_weaponDbWithKeyword[8] = "wth";

const char x1_weaponDbUnknownTargetKeywordFormat[48] = "unknown keyword '%s-target'\ncollect not,aft,wth";

const char x1_weaponDbContinueErrorFormat[24] = "'%s' is error in 'cont'";

const char x1_weaponDbNumKeyword[8] = "num";

const char x1_weaponDbEnergyKeyword[8] = "energy";

const char x1_weaponDbHardnessKeyword[16] = "hardness";

const char x1_weaponDbInfiniteKeyword[8] = "inf";

const char x1_weaponDbLockRangeKeyword[16] = "lock-range";

const char x1_weaponDbIgnoredLockRangeText[24] = "ignored 'lock-range'";

const char x1_weaponDbLockKeyword[8] = "lock";

const char x1_weaponDbShotKeyword[8] = "shot";

const char x1_weaponDbUnknownShotFormat[24] = "unknown shot '%s'";

const char x1_weaponDbMotionKeyword[8] = "mot";

const char x1_weaponDbMotionAllKeyword[8] = "mot-all";

const char x1_weaponDbAssertOpenParen[16] = "szStr[0] == '('";

const char x1_weaponDbDefaultKeyword[8] = "def";

const char x1_weaponDbSelfMotionKeyword[8] = "selfmot";

const char x1_weaponDbSelfMotionAllKeyword[16] = "selfmot-all";

const char x1_weaponDbBaseMotionKeyword[8] = "basemot";

const char x1_weaponDbBaseMotionAllKeyword[16] = "basemot-all";

const char x1_weaponDbModelKeyword[8] = "model";

const short x1_weaponDbRobotModelDirectory[12] = {24932, 24948, 30556, 24933, 28528, 23662, 28530, 28514, 92, 0, 0, 0};

const char x1_weaponDbModelAllKeyword[16] = "modelall";

const char x1_weaponDbUseKeyword[8] = "use";

const char x1_weaponDbUnknownCharNameFormat[24] = "unknown char name '%s'";

const char x1_weaponDbEquipKeyword[8] = "equip";

const char x1_weaponDbOccupyKeyword[8] = "occupy";

const char x1_weaponDbFakeKeyword[8] = "fake";

const char x1_weaponDbMassKeyword[8] = "mass";

const char x1_weaponDbWeightKeyword[8] = "weight";

const char x1_weaponDbNameKeyword[8] = "name";

const char x1_weaponDbVerticalDirectionKeyword[8] = "v-dir";

const char x1_weaponDbHorizontalDirectionKeyword[8] = "h-dir";

const char x1_weaponDbHitSoundKeyword[8] = "hitsnd";

const char x1_weaponDbShotSoundKeyword[8] = "shotsnd";

const char x1_weaponDbBackgroundSoundKeyword[8] = "bgsnd";

const char x1_weaponDbLifeSoundKeyword[8] = "lifesnd";

const char x1_weaponDbVoiceHitSoundKeyword[8] = "vhitsnd";

const char x1_weaponDbVoiceShotSoundKeyword[16] = "vshotsnd";

const char x1_weaponDbVoiceBackgroundSoundKeyword[8] = "vbgsnd";

const char x1_weaponDbVoiceLifeSoundKeyword[16] = "vlifesnd";

const char x1_weaponDbFirstWeaponArmKeyword[8] = "1wa";

const char x1_weaponDbSecondWeaponArmKeyword[8] = "2wa";

const char x1_weaponDbThirdWeaponArmKeyword[8] = "3wa";

const char x1_weaponDbDefaultArmKeyword[8] = "default";

const char x1_weaponDbShotPointKeyword[16] = "shot-pnt";

const char x1_weaponDbAssertShotPointCountInRange[48] = "pEss->m_uShotPntNum <= RG_WEAPON_SHOTPNT_MAX";

const char x1_weaponDbAssertDataIndexInRange[32] = "0 <= uDatIdx && uDatIdx < 8";
