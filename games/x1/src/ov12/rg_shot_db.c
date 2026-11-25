/*
 * OV12 original TU 25: 0x00a18668..0x00a19388 (13 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_shot_db.h"
#include "ov12/rg_simple_db.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_error.h"

/* The shot database's initial capacity and the size of one entry. */
#define RG_SHOT_DB_CAPACITY 32
#define RG_SHOT_DB_ENTRY_SIZE 16

/* The text keys and messages of the shot database file, defined below. */
extern const char x1_shotDbShotToken[];
extern const char x1_shotDbIgnoredShotFormat[];
extern const char x1_shotDbSourcePath[];
extern const char x1_shotDbModelToken[];
extern const char x1_shotDbParticleToken[];
extern const char x1_shotDbPutTextureToken[];
extern const char x1_shotDbBreakParticleKeyword[];
extern const char x1_shotDbDamageParticleKeyword[];
extern const char x1_shotDbPutTextureAllKeyword[];
extern const char x1_shotDbDamageKeyword[];
extern const char x1_shotDbLifeKeyword[];
extern const char x1_shotDbNotDamageLimitKeyword[];
extern const char x1_shotDbNotDamageTimeKeyword[];
extern const char x1_shotDbSlowTimeKeyword[];
extern const char x1_shotDbSlowRateKeyword[];
extern const char x1_shotDbAssertNameNotNil[];
extern const char x1_shotDbSpeedKeyword[];
extern const char x1_shotDbAssertEssenceNotNil[];
extern const char x1_shotDbAimKeyword[];
extern const char x1_shotDbAccuracyKeyword[];
extern const char x1_shotDbWaitKeyword[];
extern const char x1_shotDbBombSizeKeyword[];
extern const char x1_shotDbBombTimeKeyword[];
extern const char x1_shotDbBombDistanceKeyword[];
extern const char x1_shotDbChaffKeyword[];
extern const char x1_shotDbAttachTimeKeyword[];
extern const char x1_shotDbLengthKeyword[];
extern const char x1_shotDbImmediateDeadKeyword[];
extern const char x1_shotDbOnceHitKeyword[];
extern const char x1_shotDbAssertDbNotNil[];
extern const char x1_shotDbAssertDataBaseNameNotNil[];
extern const char x1_shotDbNormalTypeKeyword[];
extern const char x1_shotDbHomingTypeKeyword[];
extern const char x1_shotDbGrenadeTypeKeyword[];
extern const char x1_shotDbBeamTypeKeyword[];
extern const char x1_shotDbFireTypeKeyword[];
extern const char x1_shotDbUnknownKeywordFormat[];

/* Empty; called when the shot database is created or cleared. */
static void _EntryTemporariesShotDB(RgSimpleDB *database) {}

static void _WrapperDestruct(void *database) {
    x1_DisposeRgSimpleDB(database);
}

/* Returns the shot database singleton, creating and registering it on first use. */
RgSimpleDB *x1_InstanceOfRgShotDB(void) {
    RgSimpleDB *shot_database;

    shot_database = x1_RgSingletonIDGet(RG_SINGLETON_SHOT_DB);
    if (shot_database == 0) {
        shot_database = x1_CreateRgSimpleDB(RG_SHOT_DB_CAPACITY, RG_SHOT_DB_ENTRY_SIZE);
        _EntryTemporariesShotDB(shot_database);
        x1_RgSingletonIDEntry(RG_SINGLETON_SHOT_DB, shot_database, _WrapperDestruct);
    }
    return shot_database;
}

/* Returns the essence registered under name, or 0 when there is none. */
RgShotEssence *x1_RgShotDBGetEssence(RgSimpleDB *database, const char *name) {
    int dataID;

    dataID = x1_RgSimpleDBFind(database, name);
    if (dataID >= 0) {
        return x1_RgSimpleDBGet(database, dataID);
    }
    return 0;
}

/* Reads the keys every essence type shares; nonzero when the token was one. */
static int _ReadCommon(RgReadText *pReader, RgShotEssence *shotEssence, char *pszToken) {
    float defaultNoDamageTime;
    char value[0x80];

    if (strcmp(pszToken, x1_shotDbShotToken) == 0) {
        x1_RgReadTextGetString(pReader, value);
        x1_RgWarn(x1_shotDbIgnoredShotFormat, x1_shotDbSourcePath, 87, value);
    } else if (strcmp(pszToken, x1_shotDbModelToken) == 0) {
        x1_RgReadTextGetString(pReader, value);
        strcpy(shotEssence->modelVariant, value);
    } else if (strcmp(pszToken, x1_shotDbParticleToken) == 0) {
        x1_RgReadTextGetString(pReader, value);
        strcpy(shotEssence->particleFile, value);
    } else if (strcmp(pszToken, x1_shotDbPutTextureToken) == 0) {
        x1_RgReadTextGetString(pReader, value);
        strcpy(shotEssence->texLineFile, value);
    } else if (strcmp(pszToken, x1_shotDbBreakParticleKeyword) == 0) {
        x1_RgReadTextGetString(pReader, value);
        strcpy(shotEssence->hitEffectFile, value);
    } else if (strcmp(pszToken, x1_shotDbDamageParticleKeyword) == 0) {
        x1_RgReadTextGetString(pReader, value);
        strcpy(shotEssence->damageParticleFile, value);
    } else if (strcmp(pszToken, x1_shotDbPutTextureAllKeyword) == 0) {
        x1_RgReadTextGetString(pReader, value);
        strcpy(shotEssence->texLineFile, value);
        shotEssence->texLineWidth = x1_RgReadTextGetFloat(pReader);
        shotEssence->texLineHeight = x1_RgReadTextGetFloat(pReader);
        shotEssence->texLineColor.r = x1_RgReadTextGetInt(pReader);
        shotEssence->texLineColor.g = x1_RgReadTextGetInt(pReader);
        shotEssence->texLineColor.b = x1_RgReadTextGetInt(pReader);
    } else if (strcmp(pszToken, x1_shotDbDamageKeyword) == 0) {
        shotEssence->damage = x1_RgReadTextGetFloat(pReader);
    } else if (strcmp(pszToken, x1_shotDbLifeKeyword) == 0) {
        shotEssence->life = x1_RgReadTextGetFloat(pReader);
    } else if (strcmp(pszToken, x1_shotDbNotDamageLimitKeyword) == 0) {
        shotEssence->notDamLimit = x1_RgReadTextGetFloat(pReader);
        defaultNoDamageTime = 1.0f;
        shotEssence->slowTime = 0.5f;
        shotEssence->notDamTime = defaultNoDamageTime;
        shotEssence->slowRate = 0.5f;
    } else if (strcmp(pszToken, x1_shotDbNotDamageTimeKeyword) == 0) {
        shotEssence->notDamTime = x1_RgReadTextGetFloat(pReader);
    } else if (strcmp(pszToken, x1_shotDbSlowTimeKeyword) == 0) {
        shotEssence->slowTime = x1_RgReadTextGetFloat(pReader);
    } else if (strcmp(pszToken, x1_shotDbSlowRateKeyword) == 0) {
        shotEssence->slowRate = x1_RgReadTextGetFloat(pReader);
    } else {
        return 0;
    }
    return 1;
}

/* Allocates and reads a normal shot essence; stops at the first token that is not one of its keys. */
static RgNormalShotEssence *_ReadNormal(RgReadText *pReader) {
    char szToken[0x80];
    RgNormalShotEssence *pEss;

    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgNormalShotEssence), x1_shotDbSourcePath, 147);
    if (pReader == 0) {
        x1_assert_prog(x1_shotDbAssertNameNotNil, x1_shotDbSourcePath, 149);
    }
    x1_InitRgNormalShotEssence(pEss);
    for (;;) {
        if (x1_RgReadTextIsEOF(pReader) == 0) {
            x1_RgReadTextGetString(pReader, szToken);
            if (_ReadCommon(pReader, &pEss->common, szToken) == 0) {
                if (strcmp(szToken, x1_shotDbSpeedKeyword) == 0) {
                    pEss->speed = x1_RgReadTextGetFloat(pReader);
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

/* Reads the keys of the homing essences; nonzero when the token was one. */
static int _ReadHomingMain(RgReadText *pReader, RgHomingShotEssence *essence, char *pszToken) {
    if (essence == 0) {
        x1_assert_prog(x1_shotDbAssertEssenceNotNil, x1_shotDbSourcePath, 169);
    }
    if (pReader == 0) {
        x1_assert_prog(x1_shotDbAssertNameNotNil, x1_shotDbSourcePath, 170);
    }

    if (_ReadCommon(pReader, &essence->common, pszToken) != 0) {
        return 1;
    }
    if (strcmp(pszToken, x1_shotDbSpeedKeyword) == 0) {
        essence->speed = x1_RgReadTextGetFloat(pReader);
    } else if (strcmp(pszToken, x1_shotDbAimKeyword) == 0) {
        essence->turnRate = zgs_console_div(XRG_PI, x1_RgReadTextGetFloat(pReader));
    } else if (strcmp(pszToken, x1_shotDbAccuracyKeyword) == 0) {
        essence->cosThreshold = x1_RgReadTextGetFloat(pReader) * XRG_PI / 180.0f;
    } else if (strcmp(pszToken, x1_shotDbWaitKeyword) == 0) {
        essence->delay = x1_RgReadTextGetFloat(pReader);
    } else {
        return 0;
    }
    return 1;
}

/* Allocates and reads a homing shot essence; stops at the first token that is not one of its keys. */
static RgHomingShotEssence *_ReadHoming(RgReadText *pReader) {
    char szToken[0x80];
    RgHomingShotEssence *pEss;

    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgHomingShotEssence), x1_shotDbSourcePath, 192);
    if (pReader == 0) {
        x1_assert_prog(x1_shotDbAssertNameNotNil, x1_shotDbSourcePath, 194);
    }
    x1_InitRgHomingShotEssence(pEss);
    for (;;) {
        if (x1_RgReadTextIsEOF(pReader) == 0) {
            x1_RgReadTextGetString(pReader, szToken);
            if (_ReadHomingMain(pReader, pEss, szToken) == 0) {
                x1_RgReadTextUnget(pReader, szToken);
            } else {
                continue;
            }
        }
        break;
    }

    return pEss;
}

/* Allocates and reads a grenade essence; stops at the first token that is not one of its keys. */
static RgGrenadeEssence *_ReadGrenade(RgReadText *pReader) {
    char szToken[0x80];
    RgGrenadeEssence *grenade;

    grenade = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGrenadeEssence), x1_shotDbSourcePath, 212);
    if (pReader == 0) {
        x1_assert_prog(x1_shotDbAssertNameNotNil, x1_shotDbSourcePath, 214);
    }
    x1_InitRgGrenadeEssence(grenade);

    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (_ReadHomingMain(pReader, &grenade->homing, szToken) != 0) {
            continue;
        }
        if (strcasecmp(szToken, x1_shotDbBombSizeKeyword) == 0) {
            grenade->explosionRadius = x1_RgReadTextGetFloat(pReader);
            continue;
        }
        if (strcasecmp(szToken, x1_shotDbBombTimeKeyword) == 0) {
            grenade->duration = x1_RgReadTextGetFloat(pReader);
            continue;
        }
        if (strcasecmp(szToken, x1_shotDbBombDistanceKeyword) == 0) {
            grenade->proximity = x1_RgReadTextGetFloat(pReader);
            continue;
        }
        if (strcasecmp(szToken, x1_shotDbChaffKeyword) == 0) {
            grenade->confuseTime = x1_RgReadTextGetFloat(pReader);
            continue;
        }
        x1_RgReadTextUnget(pReader, szToken);
        break;
    }
    return grenade;
}

/* Allocates and reads a beam essence; stops at the first token that is not one of its keys. */
static RgBeamEssence *_ReadBeam(RgReadText *pReader) {
    char szToken[0x80];
    RgBeamEssence *pEss;

    pEss = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgBeamEssence), x1_shotDbSourcePath, 241);
    if (pReader == 0) {
        x1_assert_prog(x1_shotDbAssertNameNotNil, x1_shotDbSourcePath, 243);
    }
    x1_InitRgBeamEssence(pEss);
    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (_ReadCommon(pReader, &pEss->common, szToken) == 0) {
            if (strcmp(szToken, x1_shotDbSpeedKeyword) == 0) {
                pEss->speed = x1_RgReadTextGetFloat(pReader);
                continue;
            } else {
                if (strcmp(szToken, x1_shotDbAttachTimeKeyword) == 0) {
                    pEss->attachTime = x1_RgReadTextGetFloat(pReader);
                    continue;
                }
                x1_RgReadTextUnget(pReader, szToken);
            }
            break;
        }
    }

    return pEss;
}

/* Allocates and reads a fire essence; stops at the first token that is not one of its keys. */
static RgFireEssence *_ReadFire(RgReadText *pReader) {
    char szToken[0x80];
    RgFireEssence *essence;

    essence = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgFireEssence), x1_shotDbSourcePath, 265);
    if (pReader == 0) {
        x1_assert_prog(x1_shotDbAssertNameNotNil, x1_shotDbSourcePath, 267);
    }
    x1_InitRgFireEssence(essence);

    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (_ReadCommon(pReader, &essence->common, szToken) != 0) {
            continue;
        }
        if (strcmp(szToken, x1_shotDbLengthKeyword) == 0) {
            essence->length = x1_RgReadTextGetFloat(pReader);
            continue;
        }
        if (strcmp(szToken, x1_shotDbAttachTimeKeyword) == 0) {
            essence->attachTime = x1_RgReadTextGetFloat(pReader);
            continue;
        }
        if (strcmp(szToken, x1_shotDbImmediateDeadKeyword) == 0) {
            essence->immDead = 1;
            continue;
        }
        if (strcmp(szToken, x1_shotDbOnceHitKeyword) == 0) {
            essence->onceHit = 1;
            continue;
        }
        x1_RgReadTextUnget(pReader, szToken);
        break;
    }
    return essence;
}

/* Reads the shot database text file pszDataBase and registers each essence it contains in pDB. */
void x1_RgShotDBRead(RgSimpleDB *pDB, const char *pszDataBase) {
    char szToken[0x100];
    RgReadText *pReader;
    void *pEntry;

    if (pDB == 0) {
        x1_assert_prog(x1_shotDbAssertDbNotNil, x1_shotDbSourcePath, 297);
    }
    if (pszDataBase == 0) {
        x1_assert_prog(x1_shotDbAssertDataBaseNameNotNil, x1_shotDbSourcePath, 298);
    }

    pReader = x1_CreateRgReadText(pszDataBase);
    if (pReader != 0) {
        while (x1_RgReadTextIsEOF(pReader) == 0) {
            pEntry = 0;
            x1_RgReadTextGetString(pReader, szToken);

            if (strcmp(szToken, x1_shotDbNormalTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = _ReadNormal(pReader);
            } else if (strcmp(szToken, x1_shotDbHomingTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = _ReadHoming(pReader);
            } else if (strcmp(szToken, x1_shotDbGrenadeTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = _ReadGrenade(pReader);
            } else if (strcmp(szToken, x1_shotDbBeamTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = _ReadBeam(pReader);
            } else if (strcmp(szToken, x1_shotDbFireTypeKeyword) == 0) {
                x1_RgReadTextGetString(pReader, szToken);
                pEntry = _ReadFire(pReader);
            } else {
                x1_RgError(x1_shotDbUnknownKeywordFormat, x1_shotDbSourcePath, 334, pszDataBase, szToken);
            }

            if (pEntry != 0) {
                x1_RgSimpleDBEntry(pDB, pEntry, szToken);
            }
        }
        x1_DisposeRgReadText(pReader);
    }
}

/* Removes all entries from database. */
void x1_RgShotDBClear(RgSimpleDB *database) {
    if (database == 0) {
        x1_assert_prog(x1_shotDbAssertDbNotNil, x1_shotDbSourcePath, 346);
    }
    x1_RgSimpleDBClear(database);
    _EntryTemporariesShotDB(database);
}

const char x1_shotDbShotToken[8] = "shot";

const char x1_shotDbIgnoredShotFormat[24] = "ignored 'shot %s'";

const char x1_shotDbSourcePath[24] = "../rg_shot_db.euc.c";

const char x1_shotDbModelToken[8] = "model";

const char x1_shotDbParticleToken[8] = "ptcl";

const char x1_shotDbPutTextureToken[8] = "puttex";

const char x1_shotDbBreakParticleKeyword[16] = "break-ptcl";

const char x1_shotDbDamageParticleKeyword[16] = "damage-ptcl";

const char x1_shotDbPutTextureAllKeyword[16] = "puttex-all";

const char x1_shotDbDamageKeyword[8] = "damage";

const char x1_shotDbLifeKeyword[8] = "life";

const char x1_shotDbNotDamageLimitKeyword[16] = "not-dam-limit";

const char x1_shotDbNotDamageTimeKeyword[16] = "not-dam-time";

const char x1_shotDbSlowTimeKeyword[16] = "slow-time";

const char x1_shotDbSlowRateKeyword[16] = "slow-rate";

const char x1_shotDbAssertNameNotNil[16] = "pReader != NIL";

const char x1_shotDbSpeedKeyword[8] = "spd";

const char x1_shotDbAssertEssenceNotNil[16] = "pEss != NIL";

const char x1_shotDbAimKeyword[8] = "aim";

const char x1_shotDbAccuracyKeyword[16] = "accuracy";

const char x1_shotDbWaitKeyword[8] = "wait";

const char x1_shotDbBombSizeKeyword[16] = "bom-size";

const char x1_shotDbBombTimeKeyword[16] = "bom-time";

const char x1_shotDbBombDistanceKeyword[16] = "bom-dist";

const char x1_shotDbChaffKeyword[8] = "chaff";

const char x1_shotDbAttachTimeKeyword[16] = "attach-time";

const char x1_shotDbLengthKeyword[8] = "length";

const char x1_shotDbImmediateDeadKeyword[16] = "imm-dead";

const char x1_shotDbOnceHitKeyword[16] = "once-hit";

const char x1_shotDbAssertDbNotNil[16] = "pDB != NIL";

const char x1_shotDbAssertDataBaseNameNotNil[24] = "pszDataBase != NIL";

const char x1_shotDbNormalTypeKeyword[8] = "normal";

const char x1_shotDbHomingTypeKeyword[8] = "homing";

const char x1_shotDbGrenadeTypeKeyword[8] = "gre";

const char x1_shotDbBeamTypeKeyword[8] = "beam";

const char x1_shotDbFireTypeKeyword[8] = "fire";

const char x1_shotDbUnknownKeywordFormat[32] = "%s : unknown keyword : %s";
