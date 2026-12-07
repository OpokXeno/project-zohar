/*
 * Original TU 96: 0x00ab6298..0x00ab6770 (11 functions)
 */
#include "common.h"
#include "ov02/robo_param.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_order.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"

typedef int s32;

typedef struct RoboNameEntry {
    const char *name;
    float value;
} RoboNameEntry;

typedef struct RoboScriptSlot {
    s32 unk00;
    s32 unk04;
    s32 pictureIndex;
    s32 lineIndex;
} RoboScriptSlot;

typedef struct RoboIndexRow {
    s32 battleKey;
    s32 pairIndex;
    s32 pictureIndex;
    s32 lineIndex;
} RoboIndexRow;

/* Literals named by the pointer tables, defined below in address order. */
extern const char x3_gKaoguraNameEve06[];
extern const char x3_gKaoguraNameEve05[];
extern const char x3_gKaoguraNameEve04[];
extern const char x3_gKaoguraNameEve03[];
extern const char x3_gKaoguraNameEve02[];
extern const char x3_gKaoguraNameEve01[];
extern const char x3_gKaoguraNameEve00[];
extern const char x3_gKaoguraNameDinahFDead[];
extern const char x3_gKaoguraNameDinahF[];
extern const char x3_gKaoguraNameDinahBDead[];
extern const char x3_gKaoguraNameDinahB[];
extern const char x3_gKaoguraNameDinahRDead[];
extern const char x3_gKaoguraNameDinahR[];
extern const char x3_gKaoguraNameDinahDead[];
extern const char x3_gKaoguraNameDinah[];
extern const char x3_gKaoguraNameZebulunDead[];
extern const char x3_gKaoguraNameZebulun[];
extern const char x3_gKaoguraNameReubenDead[];
extern const char x3_gKaoguraNameReuben[];
extern const char x3_gKaoguraNameAsherDead[];
extern const char x3_gKaoguraNameAsher[];
extern const char x3_gKaoguraNameDummy[];
extern const char x3_gKaoguraNameOpe2Din2Reu[];
extern const char x3_gKaoguraNameOpe2Din2Zeb[];
extern const char x3_gKaoguraNameOpe2Din2Ash[];
extern const char x3_gKaoguraNameOpe2ReuZeb[];
extern const char x3_gKaoguraNameOpe2ReuDin1[];
extern const char x3_gKaoguraNameOpe2ZebDin1[];
extern const char x3_gKaoguraNameOpe2ReuAsh[];
extern const char x3_gKaoguraNameOpe2ZebAsh[];
extern const char x3_gKaoguraNameOpe2Din1Ash[];
extern const char x3_gKaoguraNameDinah2Ope[];
extern const char x3_gKaoguraNameDinah2Dead2[];
extern const char x3_gKaoguraNameDinah2Dead1[];
extern const char x3_gKaoguraNameDinah2Cmb2[];
extern const char x3_gKaoguraNameDinah2Cmb1[];
extern const char x3_gKaoguraNameDinah1Ope[];
extern const char x3_gKaoguraNameDinah1Dead2[];
extern const char x3_gKaoguraNameDinah1Dead1[];
extern const char x3_gKaoguraNameDinah1Cmb2[];
extern const char x3_gKaoguraNameDinah1Cmb1[];
extern const char x3_gKaoguraNameZebulunOpe[];
extern const char x3_gKaoguraNameZebulunDead2[];
extern const char x3_gKaoguraNameZebulunDead1[];
extern const char x3_gKaoguraNameZebulunCmb2[];
extern const char x3_gKaoguraNameZebulunCmb1[];
extern const char x3_gKaoguraNameReubenOpe[];
extern const char x3_gKaoguraNameReubenDead2[];
extern const char x3_gKaoguraNameReubenDead1[];
extern const char x3_gKaoguraNameReubenCmb2[];
extern const char x3_gKaoguraNameReubenCmb1[];
extern const char x3_gKaoguraNameAsherOpe[];
extern const char x3_gKaoguraNameAsherDead2[];
extern const char x3_gKaoguraNameAsherDead1[];
extern const char x3_gKaoguraNameAsherCmb2[];
extern const char x3_gKaoguraNameAsherCmb1[];

const RoboNameEntry x3_gRoboKaoguraEntryTable[22] = {
    {x3_gKaoguraNameDummy, 84.0f},       {x3_gKaoguraNameAsher, 80.0f},      {x3_gKaoguraNameAsherDead, 80.0f},
    {x3_gKaoguraNameReuben, 84.0f},      {x3_gKaoguraNameReubenDead, 84.0f}, {x3_gKaoguraNameZebulun, 80.0f},
    {x3_gKaoguraNameZebulunDead, 80.0f}, {x3_gKaoguraNameDinah, 81.0f},      {x3_gKaoguraNameDinahDead, 84.0f},
    {x3_gKaoguraNameDinahR, 81.0f},      {x3_gKaoguraNameDinahRDead, 84.0f}, {x3_gKaoguraNameDinahB, 81.0f},
    {x3_gKaoguraNameDinahBDead, 84.0f},  {x3_gKaoguraNameDinahF, 81.0f},     {x3_gKaoguraNameDinahFDead, 84.0f},
    {x3_gKaoguraNameEve00, 80.0f},       {x3_gKaoguraNameEve01, 80.0f},      {x3_gKaoguraNameEve02, 80.0f},
    {x3_gKaoguraNameEve03, 80.0f},       {x3_gKaoguraNameEve04, 80.0f},      {x3_gKaoguraNameEve05, 80.0f},
    {x3_gKaoguraNameEve06, 80.0f}};

const char x3_gKaoguraNameEve06[8] = "eve06";

const char x3_gKaoguraNameEve05[8] = "eve05";

const char x3_gKaoguraNameEve04[8] = "eve04";

const char x3_gKaoguraNameEve03[8] = "eve03";

const char x3_gKaoguraNameEve02[8] = "eve02";

const char x3_gKaoguraNameEve01[8] = "eve01";

const char x3_gKaoguraNameEve00[8] = "eve00";

const char x3_gKaoguraNameDinahFDead[16] = "dinah_f_dead";

const char x3_gKaoguraNameDinahF[8] = "dinah_f";

const char x3_gKaoguraNameDinahBDead[16] = "dinah_b_dead";

const char x3_gKaoguraNameDinahB[8] = "dinah_b";

const char x3_gKaoguraNameDinahRDead[16] = "dinah_r_dead";

const char x3_gKaoguraNameDinahR[8] = "dinah_r";

const char x3_gKaoguraNameDinahDead[16] = "dinah_dead";

const char x3_gKaoguraNameDinah[8] = "dinah";

const char x3_gKaoguraNameZebulunDead[16] = "zebulun_dead";

const char x3_gKaoguraNameZebulun[8] = "zebulun";

const char x3_gKaoguraNameReubenDead[16] = "reuben_dead";

const char x3_gKaoguraNameReuben[8] = "reuben";

const char x3_gKaoguraNameAsherDead[16] = "asher_dead";

const char x3_gKaoguraNameAsher[8] = "asher";

const char x3_gKaoguraNameDummy[8] = "dummy";

const char *const x3_gRoboKaoguraNamePtrTable[36] = {
    x3_gKaoguraNameDummy,       x3_gKaoguraNameAsherCmb1,    x3_gKaoguraNameAsherCmb2,    x3_gKaoguraNameAsherDead1,
    x3_gKaoguraNameAsherDead2,  x3_gKaoguraNameAsherOpe,     x3_gKaoguraNameReubenCmb1,   x3_gKaoguraNameReubenCmb2,
    x3_gKaoguraNameReubenDead1, x3_gKaoguraNameReubenDead2,  x3_gKaoguraNameReubenOpe,    x3_gKaoguraNameZebulunCmb1,
    x3_gKaoguraNameZebulunCmb2, x3_gKaoguraNameZebulunDead1, x3_gKaoguraNameZebulunDead2, x3_gKaoguraNameZebulunOpe,
    x3_gKaoguraNameDinah1Cmb1,  x3_gKaoguraNameDinah1Cmb2,   x3_gKaoguraNameDinah1Dead1,  x3_gKaoguraNameDinah1Dead2,
    x3_gKaoguraNameDinah1Ope,   x3_gKaoguraNameDinah2Cmb1,   x3_gKaoguraNameDinah2Cmb2,   x3_gKaoguraNameDinah2Dead1,
    x3_gKaoguraNameDinah2Dead2, x3_gKaoguraNameDinah2Ope,    x3_gKaoguraNameOpe2Din1Ash,  x3_gKaoguraNameOpe2ZebAsh,
    x3_gKaoguraNameOpe2ReuAsh,  x3_gKaoguraNameOpe2ZebDin1,  x3_gKaoguraNameOpe2ReuDin1,  x3_gKaoguraNameOpe2ReuZeb,
    x3_gKaoguraNameOpe2Din2Ash, x3_gKaoguraNameOpe2Din2Zeb,  x3_gKaoguraNameOpe2Din2Reu,  0};

const char x3_gKaoguraNameOpe2Din2Reu[16] = "ope2_din2_reu";

const char x3_gKaoguraNameOpe2Din2Zeb[16] = "ope2_din2_zeb";

const char x3_gKaoguraNameOpe2Din2Ash[16] = "ope2_din2_ash";

const char x3_gKaoguraNameOpe2ReuZeb[16] = "ope2_reu_zeb";

const char x3_gKaoguraNameOpe2ReuDin1[16] = "ope2_reu_din1";

const char x3_gKaoguraNameOpe2ZebDin1[16] = "ope2_zeb_din1";

const char x3_gKaoguraNameOpe2ReuAsh[16] = "ope2_reu_ash";

const char x3_gKaoguraNameOpe2ZebAsh[16] = "ope2_zeb_ash";

const char x3_gKaoguraNameOpe2Din1Ash[16] = "ope2_din1_ash";

const char x3_gKaoguraNameDinah2Ope[16] = "dinah2_ope";

const char x3_gKaoguraNameDinah2Dead2[16] = "dinah2_dead2";

const char x3_gKaoguraNameDinah2Dead1[16] = "dinah2_dead1";

const char x3_gKaoguraNameDinah2Cmb2[16] = "dinah2_cmb2";

const char x3_gKaoguraNameDinah2Cmb1[16] = "dinah2_cmb1";

const char x3_gKaoguraNameDinah1Ope[16] = "dinah1_ope";

const char x3_gKaoguraNameDinah1Dead2[16] = "dinah1_dead2";

const char x3_gKaoguraNameDinah1Dead1[16] = "dinah1_dead1";

const char x3_gKaoguraNameDinah1Cmb2[16] = "dinah1_cmb2";

const char x3_gKaoguraNameDinah1Cmb1[16] = "dinah1_cmb1";

const char x3_gKaoguraNameZebulunOpe[16] = "zebulun_ope";

const char x3_gKaoguraNameZebulunDead2[16] = "zebulun_dead2";

const char x3_gKaoguraNameZebulunDead1[16] = "zebulun_dead1";

const char x3_gKaoguraNameZebulunCmb2[16] = "zebulun_cmb2";

const char x3_gKaoguraNameZebulunCmb1[16] = "zebulun_cmb1";

const char x3_gKaoguraNameReubenOpe[16] = "reuben_ope";

const char x3_gKaoguraNameReubenDead2[16] = "reuben_dead2";

const char x3_gKaoguraNameReubenDead1[16] = "reuben_dead1";

const char x3_gKaoguraNameReubenCmb2[16] = "reuben_cmb2";

const char x3_gKaoguraNameReubenCmb1[16] = "reuben_cmb1";

const char x3_gKaoguraNameAsherOpe[16] = "asher_ope";

const char x3_gKaoguraNameAsherDead2[16] = "asher_dead2";

const char x3_gKaoguraNameAsherDead1[16] = "asher_dead1";

const char x3_gKaoguraNameAsherCmb2[16] = "asher_cmb2";

const char x3_gKaoguraNameAsherCmb1[16] = "asher_cmb1";

const RoboScriptSlot x3_gRoboScriptSlotTable[16] = {{0, 0, 1, 1},  {0, 0, 1, 2},  {0, 0, 2, 3},  {0, 0, 2, 4},
                                                 {0, 0, 5, 11}, {0, 0, 5, 12}, {0, 0, 6, 13}, {0, 0, 6, 14},
                                                 {0, 0, 7, 16}, {0, 0, 7, 17}, {0, 0, 8, 18}, {0, 0, 8, 19},
                                                 {0, 0, 3, 6},  {0, 0, 3, 7},  {0, 0, 4, 8},  {0, 0, 4, 9}};

const RoboIndexRow x3_gRoboKaoguraIndexMap[4] = {{13, 0, 1, 5}, {15, 1, 7, 20}, {14, 2, 5, 15}, {16, 3, 3, 10}};

const s32 x3_gRoboKaoguraPairCodes[4][4] = {{0, 26, 27, 28}, {26, 0, 29, 30}, {27, 29, 0, 31}, {28, 30, 31, 0}};

const s32 x3_gRoboKaoguraSecondArgTable[2][4] = {{7, 9, 11, 9}, {8, 10, 12, 10}};

const char x3_gRoboKaoguraSecondArgAssertMessage[32] = "(0 <= nMode) && (nMode < 4)";

const char x3_gRoboKaoguraSourceFile[24] = "robo_kaogura.euc.c";

const s32 x3_gRoboKaoguraThirdArgTable[8][2] = {{16, 21}, {17, 22}, {18, 23}, {19, 24},
                                             {20, 25}, {26, 32}, {29, 33}, {30, 34}};

const char x3_gRoboKaoguraThirdArgAssertMessage[32] = "(0 <= nMode) && (nMode < 2)";

#include "ov02/robo.h"

/* Returns the index-map row whose battleKey is the actor's, or 0 when the actor is null or no row has that key. */
const RoboIndexRow *x3_roboScriptIndexRowGet(const BattleActor *actor) {
    const RoboIndexRow *row;
    s32 i;

    if (actor != 0) {
        for (i = 0; i < 4; i++) {
            row = &x3_gRoboKaoguraIndexMap[i];
            if (row->battleKey == actor->battleKey) {
                return row;
            }
        }
    }
    return 0;
}

#include "main/assert_fail.h"
#include "ov02/kaogura.h"
#include "ov02/robo_battle.h"

s32 x3_storyProgressTierGet(void);

/* Resolves the face picture index (the second script argument): the key's row of gRoboKaoguraSecondArgTable gives the
 * value for the save progress tier. A key with no row stays as it is. */
s32 x3_roboFacePictureIndexResolve(s32 scriptArg) {
    s32 progressTier;
    s32 i;

    progressTier = x3_storyProgressTierGet();
    if (!((unsigned int)progressTier < 4)) {
        x3_assertFailed(x3_gRoboKaoguraSecondArgAssertMessage, x3_gRoboKaoguraSourceFile, 164);
    }
    for (i = 0; i < 2; i++) {
        if (x3_gRoboKaoguraSecondArgTable[i][0] == scriptArg) {
            scriptArg = x3_gRoboKaoguraSecondArgTable[i][progressTier];
            break;
        }
    }
    return scriptArg;
}

/* Resolves the voice line index (the third script argument): the key's row of gRoboKaoguraThirdArgTable gives the value
 * for the save progress group (tier / 2). A key with no row stays as it is. */
s32 x3_roboVoiceLineIndexResolve(s32 scriptArg) {
    s32 progressGroup;
    s32 i;

    progressGroup = x3_storyProgressTierGet() / 2;
    if (!((unsigned int)progressGroup < 2)) {
        x3_assertFailed(x3_gRoboKaoguraThirdArgAssertMessage, x3_gRoboKaoguraSourceFile, 195);
    }
    for (i = 0; i < 8; i++) {
        if (x3_gRoboKaoguraThirdArgTable[i][0] == scriptArg) {
            scriptArg = x3_gRoboKaoguraThirdArgTable[i][progressGroup];
            break;
        }
    }
    return scriptArg;
}


/* Plays a face cut-in of the actor: the row is (battleKey - 13) * 4 + slot in gRoboScriptSlotTable (slots 0 and 1 are
 * the combination lines _cmb1 and _cmb2, 2 and 3 the defeat lines _dead1 and _dead2), and its picture and voice line go
 * to faceCutInStart. */
void x3_roboFaceCutInStart(const BattleActor *actor, s32 slot) {
    s32 unitKeyIndex;
    s32 scriptSlotIndex;
    const RoboScriptSlot *scriptSlot;
    const FaceCutInImage *facePicture;
    const char **voiceLine;

    unitKeyIndex = actor->battleKey - 13;
    scriptSlotIndex = unitKeyIndex * 4 + slot;
    if ((unsigned int)scriptSlotIndex < 16) {
        scriptSlot = &x3_gRoboScriptSlotTable[scriptSlotIndex];
        facePicture = x3_roboFacePictureGet(scriptSlot->pictureIndex);
        voiceLine = x3_roboVoiceLineGet(scriptSlot->lineIndex);
        x3_faceCutInStart(0, facePicture, voiceLine, 2);
    }
}


/* Finds the first two battle units among the four unit slots that have a unit handle and that are not the leader
 * (active flag 0). The outputs get the first and second of them, or 0 when there are fewer. */
void x3_roboBattleFirstTwoFind(BattleActor **first, BattleActor **second) {
    BattleActor *candidates[4];
    BattleActor **nextCandidate;
    BattleActor *unit;
    s32 unitSlot;

    memset(candidates, 0, sizeof(candidates));
    nextCandidate = candidates;
    for (unitSlot = 0; unitSlot < 4; unitSlot++) {
        unit = x3_roboBattleUnitGet(unitSlot, x3_gRoboKaoguraSourceFile, 227);
        if (x3_battleActorHasUnitHandle(unit) && unit->isLeader == 0) {
            *nextCandidate++ = unit;
        }
    }
    *first = candidates[0];
    *second = candidates[1];
}

void x3_faceCutInSetCaptionName(s32 cutInNumber, const char **captionName);

/* Plays the strategy change lines of the one or two E.S. that were changed. With one row it plays that picture and
 * its voice line; with two, both pictures play on the two sides and the shared caption comes from the pair code. */
void x3_roboStrategyLinesPlay(const BattleActor *first, const BattleActor *second) {
    const RoboIndexRow *firstRow;
    const RoboIndexRow *secondRow;
    const FaceCutInImage *facePicture;
    const char **voiceLine;

    firstRow = x3_roboScriptIndexRowGet(first);
    secondRow = x3_roboScriptIndexRowGet(second);
    if (firstRow == 0) {
        return;
    }
    if (secondRow == 0) {
        facePicture = x3_roboFacePictureGet(firstRow->pictureIndex);
        voiceLine = x3_roboVoiceLineGet(firstRow->lineIndex);
        x3_faceCutInStart(0, facePicture, voiceLine, 2);
        return;
    }
    facePicture = x3_roboFacePictureGet(firstRow->pictureIndex);
    x3_faceCutInStart(0, facePicture, 0, 2);
    facePicture = x3_roboFacePictureGet(secondRow->pictureIndex);
    x3_faceCutInStart(1, facePicture, 0, 1);
    voiceLine = x3_roboVoiceLineGet(x3_gRoboKaoguraPairCodes[firstRow->pairIndex][secondRow->pairIndex]);
    x3_faceCutInSetCaptionName(0, voiceLine);
}

/* Returns the entry of gRoboKaoguraEntryTable for index 1..21, or 0 when out of range. */
const RoboNameEntry *x3_roboNameEntryGet(s32 entryIndex) {
    if ((unsigned int)(entryIndex - 1) < 21) {
        return &x3_gRoboKaoguraEntryTable[entryIndex];
    }
    return 0;
}

/* Returns the name pointer of gRoboKaoguraNamePtrTable for index 1..34, or 0 when out of range. */
const char *const *x3_roboNameListGet(s32 nameIndex) {
    if ((unsigned int)(nameIndex - 1) < 34) {
        return &x3_gRoboKaoguraNamePtrTable[nameIndex];
    }
    return 0;
}

/* The size of the script buffer that roboScriptBufferClear zeroes. */
#define ROBO_SCRIPT_BUFFER_BYTES 0x44


/* Gets the face picture entry: resolves the index with roboFacePictureIndexResolve (it changes with the story for
 * Dinah) and passes it to roboNameEntryGet. */
const FaceCutInImage *x3_roboFacePictureGet(s32 scriptArg) {
    return (const FaceCutInImage *)x3_roboNameEntryGet(x3_roboFacePictureIndexResolve(scriptArg));
}

const char *const *x3_roboNameListGet(s32 nameIndex);

/* Gets the voice line names: resolves the index with roboVoiceLineIndexResolve (Dinah's line changes with the story)
 * and passes it to roboNameListGet. */
const char **x3_roboVoiceLineGet(s32 scriptArg) {
    return (const char **)x3_roboNameListGet(x3_roboVoiceLineIndexResolve(scriptArg));
}

/* Zeroes the script buffer. */
void x3_roboScriptBufferClear(void *scriptBuffer) {
    memset(scriptBuffer, 0, ROBO_SCRIPT_BUFFER_BYTES);
}
