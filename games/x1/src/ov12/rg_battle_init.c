/*
 * OV12 original TU 49: 0x00a2af20..0x00a2b5e8 (6 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_actor_charid.h"
#include "ov12/rg_battle_init.h"
#include "ov12/rg_bg_builder.h"
#include "ov12/rg_error.h"
#include "ov12/rg_light.h"
#include "ov12/rg_player.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_robot_db.h"
#include "ov12/rg_robot_spec.h"
#include "ov12/rg_weapon_db.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_v_log.h"

extern const char x1_battleInitAssertInfoNotNil[];
extern const char x1_battleInitSourcePath[];
extern const unsigned char x1_battleInitEmptyString[8];
extern const char x1_battleInitAssertDstAndSrcNotNil[];
extern const char x1_battleInitUnarmedWeaponName[];
extern const char x1_battleInitBgInfoFileName[];
extern const char x1_battleInitAssertBgGroupAndNameNotNil[];
extern const char x1_battleInitCannotOpenFormat[];
extern const char x1_battleInitAssertDstNotNil[];
extern const char x1_battleInitDumpHeaderFormat[];
extern const char x1_battleInitDumpBgFormat[];
extern const char x1_battleInitDumpPlayerFormat[];
extern const char x1_battleInitDumpPositionAndWeaponFormats[];

static RgFileSysData *_CreateBg(struct RgGeomGroup *pGroup, char *pszBgName);

/* Resets every player to an empty name with default positions and directions,
 * and clears the background name, mode and enemy type. */
void x1_InitRgBattleInit(RgBattleInit *pInfo) {
    unsigned int playerIndex;
    unsigned int weaponIndex;

    if (pInfo == 0) {
        x1_assert_prog(x1_battleInitAssertInfoNotNil, x1_battleInitSourcePath, 0x1E);
    }
    for (playerIndex = 0; playerIndex < RG_BATTLE_PLAYER_MAX; playerIndex++) {
        pInfo->players[playerIndex].actorName[0] = x1_battleInitEmptyString[0];
        x1_XrgClearVector(pInfo->players[playerIndex].position);
        x1_XrgClearVector(pInfo->players[playerIndex].direction);
        pInfo->players[playerIndex].direction[2] = 1.0f;
        for (weaponIndex = 0; weaponIndex < RG_BATTLE_WEAPON_SLOTS; weaponIndex++) {
            pInfo->players[playerIndex].weapons.names[weaponIndex][0] = x1_battleInitEmptyString[0];
        }
    }
    x1_XrgSetVectorXYZ(pInfo->players[0].position, 0.0f, 2.0f, -10.0f);
    x1_XrgSetVectorXYZ(pInfo->players[1].position, 0.0f, 2.0f, 10.0f);
    x1_XrgSetVectorXYZ(pInfo->players[0].direction, 0.0f, 0.0f, 1.0f);
    x1_XrgSetVectorXYZ(pInfo->players[1].direction, 0.0f, 0.0f, -1.0f);
    pInfo->bg[0] = x1_battleInitEmptyString[0];
    pInfo->mode = 0;
    pInfo->enemyType = 0;
}

/* Copies the background name, and each player's name, position, direction
 * and weapon names, from pSrc to pDst. */
void x1_RgBattleInitCopy(RgBattleInit *pDst, RgBattleInit *pSrc) {
    int playerIndex;
    int weaponCount;
    char (*pSrcWeapon)[RG_BATTLE_NAME_SIZE];
    char (*pDstWeapon)[RG_BATTLE_NAME_SIZE];

    if ((pDst == 0) || (pSrc == 0)) {
        x1_assert_prog(x1_battleInitAssertDstAndSrcNotNil, x1_battleInitSourcePath, 57);
    }
    strcpy(pDst->bg, pSrc->bg);
    for (playerIndex = 0; playerIndex < RG_BATTLE_PLAYER_MAX; playerIndex++) {
        strcpy(pDst->players[playerIndex].actorName, pSrc->players[playerIndex].actorName);
        x1_XrgCopyVector(pDst->players[playerIndex].position, pSrc->players[playerIndex].position);
        x1_XrgCopyVector(pDst->players[playerIndex].direction, pSrc->players[playerIndex].direction);
        pSrcWeapon = pSrc->players[playerIndex].weapons.names;
        pDstWeapon = pDst->players[playerIndex].weapons.names;
        for (weaponCount = RG_BATTLE_WEAPON_SLOTS - 1; weaponCount >= 0; weaponCount--) {
            strcpy(*pDstWeapon, *pSrcWeapon);
            pDstWeapon++;
            pSrcWeapon++;
        }
    }
}

/* Creates a player for each non-empty entry, up to maxPlayers, and returns
 * how many were created. */
int x1_RgBattleInitCreatePlayers(RgBattleInit *pInfo, struct RgPlayer **ppPlayers, int maxPlayers) {
    struct RgPlayerEssence essence;
    RgSimpleDB *pWeaponDB;
    RgWeaponEssence **pSpareEssence;
    RgWeaponEssence *weaponEssence;
    RgRobotSpec *spec;
    unsigned int playerIndex;
    unsigned int weaponIndex;
    unsigned int createdCount;
    RgBattleInitPlayer *pPlayer;

    pWeaponDB = x1_InstanceOfRgWeaponDB();
    if (pInfo == 0) {
        x1_assert_prog(x1_battleInitAssertInfoNotNil, x1_battleInitSourcePath, 82);
    }
    createdCount = 0;
    playerIndex = 0;
    if (maxPlayers != 0) {
        pPlayer = pInfo->players;
        do {
            if (strcmp(pPlayer->actorName, x1_battleInitEmptyString) != 0) {
                weaponIndex = 0;
                x1_InitRgPlayerEssence(&essence);
                essence.actorID = x1_RgActorNameToCharID(pPlayer->actorName);
                x1_XrgCopyVector(essence.position, pPlayer->position);
                x1_XrgCopyVector(essence.direction, pPlayer->direction);
                essence.spec = x1_RgRobotDBGetByID(x1_InstanceOfRgRobotDB(), essence.actorID);
                pSpareEssence = essence.spareWeaponEssence;
                do {
                    weaponEssence = x1_RgWeaponDBGetEssence(pWeaponDB, pPlayer->weapons.names[weaponIndex]);
                    spec = essence.spec;
                    essence.weaponEssence[weaponIndex] = weaponEssence;
                    *pSpareEssence = (spec == 0) ? x1_RgWeaponDBGetEssence(pWeaponDB, x1_battleInitUnarmedWeaponName)
                                                 : x1_RgWeaponDBGetEssence(pWeaponDB, spec->sude);
                    pSpareEssence++;
                    weaponIndex++;
                } while (weaponIndex < RG_BATTLE_WEAPON_SLOTS);
                ppPlayers[createdCount] = x1_CreateRgPlayer(&essence);
                createdCount++;
            }
            pPlayer++;
            playerIndex++;
        } while ((playerIndex < RG_BATTLE_PLAYER_MAX) && (createdCount < maxPlayers));
    }
    return createdCount;
}

/* Builds the background named by the battle init into pGroup. */
RgFileSysData *x1_RgBattleInitCreateBg(RgBattleInit *pInfo, struct RgGeomGroup *pGroup) {
    if (pInfo == 0) {
        x1_assert_prog(x1_battleInitAssertInfoNotNil, x1_battleInitSourcePath, 0x83);
    }
    return _CreateBg(pGroup, pInfo->bg);
}

/* Reads the background table from rg_bg.info and builds the named background
 * into pGroup. Returns its load data, or 0 when the table cannot be opened. */
static RgFileSysData *_CreateBg(struct RgGeomGroup *pGroup, char *pszBgName) {
    struct RgReadText *pReader;
    struct RgBgBuilder *pBuilder;
    RgFileSysData *pLoadData;

    pReader = x1_CreateRgReadText(x1_battleInitBgInfoFileName);
    if ((pGroup == 0) || (pszBgName == 0)) {
        x1_assert_prog(x1_battleInitAssertBgGroupAndNameNotNil, x1_battleInitSourcePath, 148);
    }
    if (pReader == 0) {
        x1_RgWarn(x1_battleInitCannotOpenFormat, x1_battleInitSourcePath, 151, x1_battleInitBgInfoFileName);
        return 0;
    }
    pBuilder = x1_CreateRgBgBuilder(pGroup);
    x1_RgBgBuilderBuildFromText(pBuilder, pReader, pszBgName);
    pLoadData = x1_RgBgBuilderGetLoadData(pBuilder);
    x1_RgBgBuilderGetLight(pBuilder, x1_InstanceOfGlobalLight());
    x1_DisposeRgBgBuilder(pBuilder);
    x1_DisposeRgReadText(pReader);
    return pLoadData;
}

/* Logs the battle init header, background, players and weapon names. */
void x1_RgBattleInitDump(RgBattleInit *pDst) {
    RgBattleInitPlayer *pPlayer;
    int playerIndex;
    int weaponIndex;

    if (pDst == 0) {
        x1_assert_prog(x1_battleInitAssertDstNotNil, x1_battleInitSourcePath, 173);
    }
    x1_XrgLog(x1_battleInitDumpHeaderFormat, x1_battleInitSourcePath, 175, pDst);
    x1_XrgLog(x1_battleInitDumpBgFormat, x1_battleInitSourcePath, 176, pDst->bg);
    playerIndex = 0;
    for (; playerIndex < RG_BATTLE_PLAYER_MAX; playerIndex++) {
        pPlayer = &pDst->players[playerIndex];
        x1_XrgLog(x1_battleInitDumpPlayerFormat, x1_battleInitSourcePath, 179, pPlayer->actorName);
        x1_XrgLog(x1_battleInitDumpPositionAndWeaponFormats, x1_battleInitSourcePath, 180, pPlayer->position[0],
               pPlayer->position[1], pPlayer->position[2]);
        for (weaponIndex = 0; weaponIndex < RG_BATTLE_WEAPON_SLOTS; weaponIndex++) {
            x1_XrgLog(x1_battleInitDumpPositionAndWeaponFormats + 24, x1_battleInitSourcePath, 182, weaponIndex,
                   pPlayer->weapons.names[weaponIndex]);
        }
    }
}

const char x1_battleInitAssertInfoNotNil[] = "pInfo != NIL";

const char x1_battleInitSourcePath[] = "../rg_battle_init.euc.c";

const unsigned char x1_battleInitEmptyString[8] = "";

const char x1_battleInitAssertDstAndSrcNotNil[32] = "pDst != NIL && pSrc != NIL";

const char x1_battleInitUnarmedWeaponName[8] = "UNARMED";

const char x1_battleInitBgInfoFileName[16] = "rg_bg.info";

const char x1_battleInitAssertBgGroupAndNameNotNil[40] = "pBgGroup != NIL && pszBgName != NIL";

const char x1_battleInitCannotOpenFormat[24] = "cannot open '%s'";

const char x1_battleInitAssertDstNotNil[16] = "pDst != NIL";

const char x1_battleInitDumpHeaderFormat[32] = "**** dump battle init %p ****\n";

const char x1_battleInitDumpBgFormat[16] = "  BG : %s\n";

const char x1_battleInitDumpPlayerFormat[16] = "  PLAYER : %s\n";

const char x1_battleInitDumpPositionAndWeaponFormats[24] = "  POS    : %f %f %f\n";

const char x1_battleInitWeaponDumpFormat[24] = "     WPN (%d) : %s\n";
