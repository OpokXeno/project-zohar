/*
 * Battle formation records: the party and enemy formation tables, the pick of the next enemy entry and the placement of
 * both sides. The file also holds the native method table of the battle scripts (the "bat" module).
 */
#include "common.h"
#include "main/gameLoop.h"
#include "ov02/formation_records.h"
#include "ov02/battle_turn_order.h"
#include "ov02/battleMapRecord.h"
#include "ov02/battle_advance.h"
#include "shared.h"
#include "main/partyRoster.h"
#include "main/battle_shared.h"
#include "ov02/battle_data_records.h"
#include "main/find_native_method.h"

extern SbNativeMethod x3_gBatNativeTable[];
extern const char x3_gBatModuleName[8];
s32 x3_sbNativeOwnerAdd(const char *, SbNativeMethod *);

/* Registers the "bat" native module of the battle scripts (name and native table) with sbNativeOwnerAdd, then resets
 * the background music state. */
void x3_batNativesInit(void) {
    x3_sbNativeOwnerAdd(x3_gBatModuleName, x3_gBatNativeTable);
    x3_battleMapStateReset();
}

/* Entry of the battle script natives set-up (see batNativesInit). */
void x3_batNativesRegister(void) {
    x3_batNativesInit();
}

extern f32 x3_gBattleMapAngle;
extern s32 x3_gMapFieldType;

/* Zeroes the battle map angle and the map field type. */
void x3_battleMapStateReset(void) {
    x3_gBattleMapAngle = 0.0f;
    x3_gMapFieldType = 0;
}

/* Returns the party formation record table. */
FormationRecord *x3_partyRecordTableGet(void) {
    return (FormationRecord *)x3_partyRecordTable;
}

/* Returns the enemy formation record table. */
FormationRecord *x3_enemyRecordTableGet(void) {
    return (FormationRecord *)x3_enemyRecordTable;
}

/* The whole tables, copied from their defaults. The enemy copy is large enough that GCC emits a loop with an alignment
 * test (ld/sd fast path, ldl/ldr fallback). */
typedef struct PartyRecordTable {
    FormationRecord partyRecords[PARTY_RECORD_COUNT];
} PartyRecordTable;

typedef struct EnemyRecordTable {
    FormationRecord enemyRecords[ENEMY_RECORD_COUNT];
} EnemyRecordTable;

extern PartyRecordTable x3_gPartyRecordDefaults;

extern EnemyRecordTable x3_gEnemyRecordDefaults;

/* Copies the default party and enemy records into the two formation tables. */
void x3_formationTablesInit(void) {
    *(PartyRecordTable *)x3_partyRecordTableGet() = x3_gPartyRecordDefaults;
    *(EnemyRecordTable *)x3_enemyRecordTableGet() = x3_gEnemyRecordDefaults;
}

/* Scan and candidate limits of formationPickEntry. */
#define BLOCK_ENTRY_ID_COUNT 5
#define BLOCK_ENTRY_SCAN_END 0x191
#define FORMATION_CANDIDATE_MAX 0x40
#define FORMATION_CANDIDATE_BYTES 0x100
/* Party slots placed by formationBuild, and the party size from which only FORMATION_PARTY_SLOTS are kept. */
#define FORMATION_PARTY_SLOTS 3

static s32 gFormationCandidates[64];


/* Picks the formation entry of the next enemy: a block whose lead key matches gBattleRequest and whose unit keys are
 * all listed in gBattleRequest, chosen at random from the candidates. Returns the entry's unk_05, or 0 without a
 * candidate. */
s32 x3_formationPickEntry(void) {
    FormationRecord *enemyRecords;
    BlockEntry *candidateBlock;
    s32 candidateCount;
    s32 rank;
    s32 i;
    s32 j;
    s32 k;
    s32 allIdsListed;
    s32 entryNumber;

    candidateCount = 0;
    enemyRecords = x3_enemyRecordTableGet();
    memset(gFormationCandidates, 0, FORMATION_CANDIDATE_BYTES);
    for (i = 0; i < 5; i++) {
        enemyRecords[i].entryId = 0;
    }
    rank = 0;
    if ((u32)GAME_LOOP_BLOCK->activeHandle > 0x1010000) {
        rank = GAME_LOOP_BLOCK->activeHandle - 0x1010000;
    }
    for (i = 1; i < BLOCK_ENTRY_SCAN_END; i++) {
        candidateBlock = x3_battleFormationEntryGet(i);
        allIdsListed = 1;
        if (candidateBlock->ids[0] == x3_gBattleRequest.unk_00 &&
            (candidateBlock->unk_06 == 0 || candidateBlock->unk_06 == rank)) {
            for (j = 0; j < BLOCK_ENTRY_ID_COUNT && allIdsListed; j++) {
                if (candidateBlock->ids[j] != 0) {
                    for (k = 0; k < x3_gBattleRequest.unk_04; k++) {
                        if (candidateBlock->ids[j] == x3_gBattleRequest.unk_08[k]) {
                            break;
                        }
                    }
                    if (k >= x3_gBattleRequest.unk_04) {
                        allIdsListed = 0;
                    }
                }
            }
            if (allIdsListed && candidateCount < FORMATION_CANDIDATE_MAX) {
                gFormationCandidates[candidateCount++] = i;
            }
        }
    }
    if (candidateCount <= 0) {
        /* An empty loop, as in the original. */
        for (i = 0; i < x3_gBattleRequest.unk_04; i++) {
        }
        enemyRecords[0].entryId = x3_gBattleRequest.unk_00;
        return 0;
    }
    entryNumber = gFormationCandidates[x3_rnd(candidateCount - 1)];
    candidateBlock = x3_battleFormationEntryGet(entryNumber);
    for (i = 0; i < BLOCK_ENTRY_ID_COUNT; i++) {
        enemyRecords[i].entryId = candidateBlock->ids[i];
    }
    x3_advanceBlockGet()->blockEntryNumber = entryNumber;
    return candidateBlock->unk_05;
}

void x3_formationPlaceRecords(FormationRecord *sideRecords, s32 side, s32 sideCount);

/* Fills the party and enemy records from the roster, then places both sides. */
void x3_formationBuild(void) {
    FormationRecord *partyRecords;
    s32 rosterCount;
    s32 i;

    partyRecords = x3_partyRecordTableGet();
    rosterCount = x3_battleRosterEntryIdCountGet(0);
    if (rosterCount < 0) {
        rosterCount = 0;
    } else {
        rosterCount = (rosterCount >= PARTY_RECORD_COUNT) ? FORMATION_PARTY_SLOTS : rosterCount;
    }
    for (i = 0; i < rosterCount; i++) {
        partyRecords[i].entryId = x3_battleRosterEntryIdGet(i, 0);
    }
    x3_formationPlaceRecords(x3_partyRecordTableGet(), 0, FORMATION_PARTY_SLOTS);
    x3_formationPlaceRecords(x3_enemyRecordTableGet(), 1, 5);
}

/* Places the records of one side: x steps out by the previous width and gap, the facing and z follow the side and the
 * battle start mode, and entry 0xAA gets x 0 and z -2000. side 0 is the party, 1 the enemies. */
void x3_formationPlaceRecords(FormationRecord *sideRecords, s32 side, s32 sideCount) {
    s32 previous;
    s32 widest;
    s32 centerOffset;
    s32 i;
    s32 gap;
    float facing;

    previous = 0;
    widest = 0;
    centerOffset = 0;
    for (i = 0; i < sideCount; i++) {
        if (sideRecords[i].entryId != 0 && sideRecords[i].entryId != 0xAA) {
            s32 width = x3_batUnitRecordGet(sideRecords[i].entryId)->percent;
            if (previous == 0) {
                sideRecords[i].x = 0;
            } else {
                gap = x3_formationEntryGap(sideRecords[i].entryId);
                gap += centerOffset;
                gap += width + previous;
                sideRecords[i].x = gap;
                centerOffset = gap;
            }
            previous = width;
            if (widest < previous) {
                widest = previous;
            }
        }
    }
    if (side == 0) {
        facing = (x3_battleStartModeGet() & 2) ? 0.0f : PI_F;
        widest += 250;
    } else {
        facing = (x3_battleStartModeGet() & 1) ? PI_F : 0.0f;
        widest = -widest - 250;
    }
    centerOffset /= 2;
    for (i = 0; i < sideCount; i++) {
        if (sideRecords[i].entryId != 0) {
            sideRecords[i].facing = facing;
            if (sideRecords[i].entryId != 0xAA) {
                sideRecords[i].z = widest;
                sideRecords[i].x -= centerOffset;
            } else {
                sideRecords[i].x = 0;
                sideRecords[i].z = -2000;
            }
        }
    }
}

/* Returns the gap that formationPlaceRecords adds before an entry, by the size bits (0x300) of its motion flags. */
s32 x3_formationEntryGap(s32 entryId) {
    s32 gap;

    switch (x3_batUnitRecordGet(entryId)->motionFlags & 0x300) {
    case 0x100: gap = 0x15E; break;
    case 0x200: gap = 0x1C2; break;
    case 0x300: gap = 0x258; break;
    default: gap = 0x96; break;
    }
    return gap;
}

/* Native method table of the battle scripts (the "bat" module, not music): name, function, argument count; a null name
 * ends it. */
int x3_VPadDisable(SbThread *thread, int *status);
int x3_VPadEnable(SbThread *thread, int *status);
int x3_VPadSet(SbThread *thread, int *status);
int x3_batScale(SbThread *thread, int *status);
int x3_batSetLight(SbThread *thread, int *status);
int x3_batEneSet(SbThread *thread, int *status);
int x3_batMapFieldTypeSet(SbThread *thread, int *status);
int x3_batRainLoadWait(SbThread *thread, int *status);
int x3_batInitLight(SbThread *thread, int *status);
int x3_batRainOff(SbThread *thread, int *status);
int x3_partsHide(SbThread *thread, int *status);
int x3_partsShow(SbThread *thread, int *status);
int x3_batCaption(SbThread *thread, int *status);
int x3_batCaptionWait(SbThread *thread, int *status);
int x3_batSetFog(SbThread *thread, int *status);
int x3_batTecParaGet(SbThread *thread, int *status);
int x3_batPartyParaGet(SbThread *thread, int *status);
int x3_batUnitParaGet(SbThread *thread, int *status);
int x3_batUnitParaSet(SbThread *thread, int *status);
int x3_batPartyParaSet(SbThread *thread, int *status);
int x3_batThinkChk(SbThread *thread, int *status);
int x3_batTgtBicGet(SbThread *thread, int *status);
int x3_batMsgOff(SbThread *thread, int *status);
int x3_batMsgOn(SbThread *thread, int *status);
int x3_batLearnSPSet(SbThread *thread, int *status);
int x3_batTgtGet(SbThread *thread, int *status);
int x3_batRnd(SbThread *thread, int *status);
int x3_batMapAngle(SbThread *thread, int *status);
int x3_batSpAdd(SbThread *thread, int *status);
int x3_batMsgOpen(SbThread *thread, int *status);
int x3_batMsgClose(SbThread *thread, int *status);
int x3_batMapColor(SbThread *thread, int *status);
int x3_batTgtBicOnlyChk(SbThread *thread, int *status);
int x3_batLearnElSet(SbThread *thread, int *status);
int x3_batBgm(SbThread *thread, int *status);
int x3_batAdxPlay(SbThread *thread, int *status);
int x3_batAdxWait(SbThread *thread, int *status);
int x3_batRainLoad(SbThread *thread, int *status);
int x3_batRain(SbThread *thread, int *status);
int x3_batCinemaOn(SbThread *thread, int *status);
int x3_batCinemaOff(SbThread *thread, int *status);
int x3_batThinkSet(SbThread *thread, int *status);
int x3_batBoostAct(SbThread *thread, int *status);
int x3_batLiveGet(SbThread *thread, int *status);
int x3_batThinkG(SbThread *thread, int *status);
int x3_batMotGet(SbThread *thread, int *status);
int x3_batThinkDmgG(SbThread *thread, int *status);
int x3_batMotSet(SbThread *thread, int *status);
int x3_batFaceSet(SbThread *thread, int *status);
int x3_batStatSet(SbThread *thread, int *status);
int x3_batStatBadProtect(SbThread *thread, int *status);
int x3_batStatClr(SbThread *thread, int *status);
int x3_batStatGet(SbThread *thread, int *status);
int x3_batBoost(SbThread *thread, int *status);
int x3_batBoostChk(SbThread *thread, int *status);
int x3_batSndMode(SbThread *thread, int *status);
int x3_batMsgWait(SbThread *thread, int *status);
int x3_batShowCursor(SbThread *thread, int *status);
int x3_batTutorial(SbThread *thread, int *status);
int x3_batHideCursor(SbThread *thread, int *status);

SbNativeMethod x3_gBatNativeTable[61] = {
    {"thinkG", x3_batThinkG, 1},
    {"thinkDmgG", x3_batThinkDmgG, 1},
    {"thinkSet", x3_batThinkSet, 4},
    {"tgtGet", x3_batTgtGet, 2},
    {"tgtBicGet", x3_batTgtBicGet, 3},
    {"tgtBicOnlyChk", x3_batTgtBicOnlyChk, 2},
    {"unitParaGet", x3_batUnitParaGet, 2},
    {"unitParaSet", x3_batUnitParaSet, 3},
    {"tecParaGet", x3_batTecParaGet, 2},
    {"partyParaGet", x3_batPartyParaGet, 2},
    {"partyParaSet", x3_batPartyParaSet, 3},
    {"thinkChk", x3_batThinkChk, 3},
    {"statGet", x3_batStatGet, 2},
    {"statSet", x3_batStatSet, 3},
    {"statClr", x3_batStatClr, 3},
    {"boost", x3_batBoost, 2},
    {"boostChk", x3_batBoostChk, 2},
    {"boostAct", x3_batBoostAct, 1},
    {"statBadProtect", x3_batStatBadProtect, 3},
    {"spAdd", x3_batSpAdd, 2},
    {"rnd", x3_batRnd, 1},
    {"VPadEnable", x3_VPadEnable, 0},
    {"VPadDisable", x3_VPadDisable, 0},
    {"VPadSet", x3_VPadSet, 1},
    {"msgOn", x3_batMsgOn, 1},
    {"msgOff", x3_batMsgOff, 0},
    {"msgOpen", x3_batMsgOpen, 3},
    {"msgWait", x3_batMsgWait, 0},
    {"msgClose", x3_batMsgClose, 0},
    {"tutorial", x3_batTutorial, 0},
    {"showCursor", x3_batShowCursor, 2},
    {"hideCursor", x3_batHideCursor, 0},
    {"setFog", x3_batSetFog, 8},
    {"initLight", x3_batInitLight, 0},
    {"setLight", x3_batSetLight, 1},
    {"mapAngle", x3_batMapAngle, 2},
    {"mapColor", x3_batMapColor, 3},
    {"learnSPset", x3_batLearnSPSet, 1},
    {"learnElset", x3_batLearnElSet, 1},
    {"mapFieldType", x3_batMapFieldTypeSet, 1},
    {"sndMode", x3_batSndMode, 1},
    {"bgm", x3_batBgm, 1},
    {"adxPlay", x3_batAdxPlay, 1},
    {"adxWait", x3_batAdxWait, 0},
    {"caption", x3_batCaption, 1},
    {"captionWait", x3_batCaptionWait, 0},
    {"scale", x3_batScale, 2},
    {"rainLoad", x3_batRainLoad, 0},
    {"rainLoadWait", x3_batRainLoadWait, 0},
    {"rain", x3_batRain, 0},
    {"rainOff", x3_batRainOff, 0},
    {"faceSet", x3_batFaceSet, 2},
    {"eneSet", x3_batEneSet, 0},
    {"partsHide", x3_partsHide, 2},
    {"partsShow", x3_partsShow, 2},
    {"cinemaOn", x3_batCinemaOn, 0},
    {"cinemaOff", x3_batCinemaOff, 0},
    {"motSet", x3_batMotSet, 2},
    {"motGet", x3_batMotGet, 1},
    {"liveGet", x3_batLiveGet, 1},
    {0, 0, 0},
};

/* Name of the battle script native module. */
const char x3_gBatModuleName[8] = "bat";

/* Default party formation records, copied by formationTablesInit. */
PartyRecordTable x3_gPartyRecordDefaults = {{
    {5, 0, 0, 0.0f},
    {7, 0, 0, 0.0f},
    {4, 0, 0, 0.0f},
    {0, 0, 0, 0.0f},
}};

/* Default enemy formation records, copied by formationTablesInit. */
EnemyRecordTable x3_gEnemyRecordDefaults = {{
    {20, 0, 0, 0.0f},
    {21, 0, 0, 0.0f},
    {0, 0, 0, 0.0f},
    {0, 0, 0, 0.0f},
    {0, 0, 0, 0.0f},
    {0, 0, 0, 0.0f},
}};

/* .bss: the uninitialized data of this file, in address order. */
static s32 gFormationCandidates[64];
