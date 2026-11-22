#include "common.h"
#include "main/xenoActor.h"
#include "main/battle_result.h"
#include "main/xgl_render.h"
#include "shared.h"
#include "main/font_obj.h"
#include "main/menu_draw.h"
#include "ov01/calc.h"
#include "ov01/data_box.h"
#include "main/game_camera.h"
#include "main/game_data.h"
#include "main/pt_member.h"
#include "ov01/scene.h"
#include "main/fade_ctrl.h"
#include "main/bg_layer.h"
#include "main/se_bank_load.h"
#include "main/res_get_path.h"
#include "main/xgl_cd.h"
#include "x2_text.h"
#include "x2_frame.h"

/* Battle result screen: scene states (battleResultState), its frame timing and the display limits of the figures. */
enum BattleResultState {
    BATTLE_RESULT_STATE_COUNT_UP = 0,
    BATTLE_RESULT_STATE_TALLY = 1,
    BATTLE_RESULT_STATE_SUMMARY = 2,
    BATTLE_RESULT_STATE_ENTRY_LIST = 4
};
/* Frames of the count-up before the tally starts, and frames per second for the clear time. */
#define BATTLE_RESULT_COUNT_FRAMES 180
#define BATTLE_RESULT_FRAMES_PER_SECOND 30
/* Largest clear time shown (99:59:59 at 30 frames per second). */
#define BATTLE_RESULT_CLEAR_TIME_CAP 0xA4CB7F
/* Largest score (eight digits) and largest five-digit figure of the score parts. */
#define BATTLE_RESULT_SCORE_CAP 0x05F5E0FFULL
#define BATTLE_RESULT_PART_CAP 0x1869FULL
/* Menu text ids: the list heading and the unit that follows each count. */
#define BATTLE_RESULT_TXD_HEADING 0xE5
#define BATTLE_RESULT_TXD_COUNT_UNIT 0xE6

extern int x2_battleResultScoreMax;
/* The rows calcResult (ov01 calc.c) fills, one per party unit. */
extern struct BattleResultRow *x2_battleResultRows;
extern int (*x2_battleResultStats)[4];
extern unsigned char x2_battleResultScoreDashes[];
extern unsigned char x2_battleResultSignedDashes[];
extern const unsigned char x2_battleResultTextSetup[];
extern unsigned char x2_battleResultTitle[];
extern int x2_battleResultState;
extern int x2_battleResultStateTimer;
extern int x2_battleResultMemberCount;
extern int x2_battleResultEntryCount;
extern int x2_battleResultClearFrames;
extern signed char x2_battleResultCdServiceResult;
long long __udivdi3(long long a, long long b);
void x2_battleResultDrawEntries(int x, int y);

/* Font colours of the highlight shadow and fill (packed float 1.0 with colour words). */
#define RESULT_SHADOW_COLOUR 0x3F80000080000000LL
#define RESULT_FILL_COLOUR 0x3F80000080407080LL
/* Result row: label, the score and time values, and the adjusted sub-row for entry index. */
void x2_battleResultDrawRow(int x, int y, int index, int tally) {
    struct BattleResultRow *row;
    PartyMember *record;
    PartyMemberStatus *label;
    PartyMemberExpPoints *valueRecord;
    StatBlock *stats;
    int wideOffset;
    int subFrameY;
    int cardX;
    int lowerRowY;
    int adjust;
    int scoreRowY;
    int markerY;
    int markerX;
    int markerFillX;
    unsigned long long total;
    unsigned long long rest;

    row = x2_battleResultRows + index;
    record = x2_ptFindRecord(row->key);
    if (record == 0) {
        return;
    }
    label = record->status;
    stats = x2_calcTotalParaMenu(record->id);
    valueRecord = record->limits;
    if (row->key >= 11) {
        x -= 8;
        wideOffset = 17;
    } else {
        wideOffset = 0;
    }
    x2_panelDrawNineSlice(x2_menuPanelFrame, x, y, wideOffset + 374, 106);
    x2_menuDrawSplitFrame(x + 4, y + 5, wideOffset + 366, 96, wideOffset + 176);
    cardX = x + wideOffset;
    x2_menuDrawOutlineFrame(x + 13, y + 28, wideOffset + 173, 66);
    subFrameY = y + 53;
    x2_menuDrawOutlineFrame(cardX + 191, subFrameY, 100, 41);
    adjust = tally != x2_battleResultScoreMax ? row->levelGain : 0;
    x2_panelDrawNineSlice(x2_menuPanelFrame, x + 21, y + 35, wideOffset + 157, 39);
    x2_menuDrawIndexedIcon(x + 27, y + 10, label->memberIndex);
    x2_menuDrawCell(288, x + 68, y + 8, 17);
    x2_textDrawShadow(x + 73, y + 11, label->text, 0xFE00ULL << 46);
    x2_menuDrawLevelShadow(x + wideOffset + 140, y + 7, stats->expLevel - adjust);
    if (row->levelGain != 0) {
        if (adjust == 0) {
            x2_menuDrawCell(396, x + wideOffset + 240, y + 3, 17);
        }
        adjust = 0;
        if (tally != x2_battleResultScoreMax) {
            adjust = row->maxHpGain;
        }
        if (wideOffset != 0) {
            x2_menuDrawHpWideShadow(x + 69, y + 36, stats->hp, stats->maxHp - adjust);
        } else {
            x2_menuDrawHpShadow(x + 69, y + 36, stats->hp, stats->maxHp - adjust);
        }
        adjust = tally != x2_battleResultScoreMax ? row->maxEpGain : 0;
        if (wideOffset != 0) {
            x2_menuDrawEpWideShadow(x + 69, y + 52, stats->ep, stats->maxEp - adjust);
        } else {
            x2_menuDrawEpShadow(x + 69, y + 52, stats->ep, stats->maxEp - adjust);
        }
    } else {
        if (wideOffset != 0) {
            x2_menuDrawHpWideShadow(x + 69, y + 36, stats->hp, stats->maxHp);
        } else {
            x2_menuDrawHpShadow(x + 69, y + 36, stats->hp, stats->maxHp);
        }
        if (wideOffset != 0) {
            x2_menuDrawEpWideShadow(x + 69, y + 52, stats->ep, stats->maxEp);
        } else {
            x2_menuDrawEpShadow(x + 69, y + 52, stats->ep, stats->maxEp);
        }
    }
    x2_fontObjSetColor(RESULT_SHADOW_COLOUR);
    x2_menuDrawStatIcon(5, x + 70, y + 74, 0xFE00ULL << 46);
    x2_fontObjSetColor(0x3F80000080665B6EULL);
    x2_menuDrawStatIcon(5, x + 69, y + 71, 0xFE00ULL << 46);
    x2_fontObjResetColor();
    if (tally == x2_battleResultScoreMax) {
        lowerRowY = y + 75;
        x2_textDrawDecimalAltShadow(x + wideOffset + 117, lowerRowY, valueRecord->next_level_exp, 8, 0xFE00ULL << 46);
    } else {
        lowerRowY = y + 75;
        x2_textDrawDecimalAltShadow(x + wideOffset + 117, lowerRowY, x2_battleResultStats[0][index], 8, 0xFE00ULL << 46);
    }
    x2_fontObjSetColor(RESULT_SHADOW_COLOUR);
    scoreRowY = y + 32;
    markerX = x + wideOffset + 199;
    x2_menuDrawStatIcon(6, markerX, scoreRowY, 0xFE00ULL << 46);
    adjust = y + 57;
    x2_menuDrawStatIcon(2, markerX, adjust, 0xFE00ULL << 46);
    x2_menuDrawStatIcon(3, markerX, lowerRowY, 0xFE00ULL << 46);
    x2_fontObjSetColor(0x3F80000080665B6EULL);
    markerFillX = markerX - 1;
    markerY = y + 29;
    x2_menuDrawStatIcon(6, markerFillX, markerY, 0xFE00ULL << 46);
    x2_fontObjSetColor(0x3F800000807F5747ULL);
    x2_menuDrawStatIcon(2, markerFillX, y + 54, 0xFE00ULL << 46);
    x2_menuDrawStatIcon(3, markerFillX, y + 72, 0xFE00ULL << 46);
    x2_fontObjResetColor();
    total = row->expGain;
    total = __udivdi3(total * tally, x2_battleResultScoreMax);
    total += x2_battleResultStats[3][index];
    if (total > BATTLE_RESULT_SCORE_CAP) {
        total = BATTLE_RESULT_SCORE_CAP;
    }
    x2_textDrawDecimalAltShadow(x + wideOffset + 226, scoreRowY, (int)total, 10, 0xFE00ULL << 46);
    if (row->key >= 11) {
        x2_textDrawShadow(cardX + 238, adjust, x2_battleResultScoreDashes, 0xFE00ULL << 46);
        x2_textDrawShadow(cardX + 238, lowerRowY, x2_battleResultScoreDashes, 0xFE00ULL << 46);
        x2_textDrawShadow(cardX + 302, adjust, x2_battleResultSignedDashes, 0xFE00ULL << 46);
        x2_textDrawShadow(cardX + 302, lowerRowY, x2_battleResultSignedDashes, 0xFE00ULL << 46);
    } else {
        unsigned long long part;

        part = row->classPointsGain;
        part = __udivdi3(part * tally, x2_battleResultScoreMax) + x2_battleResultStats[1][index];
        if (part > BATTLE_RESULT_PART_CAP) {
            part = BATTLE_RESULT_PART_CAP;
        }
        x2_textDrawDecimalShadow(cardX + 238, adjust, (int)part, 5, 0xFE00ULL << 46);
        part = row->classPointsGain;
        part = part * (x2_battleResultScoreMax - tally);
        part = __udivdi3(part, x2_battleResultScoreMax);
        x2_textDrawSignedDecimalShadow(cardX + 300, adjust, (int)part, 5, 0xFE00ULL << 46);
        part = row->skillPointsGain;
        part = __udivdi3(part * tally, x2_battleResultScoreMax) + x2_battleResultStats[2][index];
        if (part > BATTLE_RESULT_PART_CAP) {
            part = BATTLE_RESULT_PART_CAP;
        }
        x2_textDrawDecimalShadow(cardX + 238, lowerRowY, (int)part, 5, 0xFE00ULL << 46);
        part = row->skillPointsGain;
        part = part * (x2_battleResultScoreMax - tally);
        part = __udivdi3(part, x2_battleResultScoreMax);
        x2_textDrawSignedDecimalShadow(cardX + 300, lowerRowY, (int)part, 5, 0xFE00ULL << 46);
    }
    rest = row->expGain;
    rest = rest * (x2_battleResultScoreMax - tally);
    rest = __udivdi3(rest, x2_battleResultScoreMax);
    x2_textDrawSignedDecimalShadow(x + wideOffset + 300, scoreRowY, (int)rest, 5, 0xFE00ULL << 46);
    x2_menuDrawShortOutlineFrame(x + wideOffset + 191, markerY, 170, 21);
    x2_menuDrawShortOutlineFrame(x + wideOffset + 294, y + 53, 67, 41);
}

/* One 16-byte entry: a (category, id) pair, its repeat count and the highlight flag. */
struct BattleResultEntry {
    int category;
    int id;
    int count;
    int highlight;
};

/* Entry records built by battleResultBuildEntries and their count. */
extern struct BattleResultEntry *x2_battleResultEntries;

/* Pixels between entry rows in the list. */
#define RESULT_ROW_HEIGHT 0x14

extern const unsigned char x2_battleResultHeadingStyleText[];
extern const char x2_battleResultCountFormat[];

/* Draws the entry list: each 16-byte record dispatches by type to a draw helper. */
void x2_battleResultDrawEntries(int x, int y) {
    unsigned char countText[16];
    int i;
    char *itemText;
    int highlighted;

    i = 0;
    highlighted = 0;
    x2_panelDrawNineSlice(x2_menuPanelFrame, x, y, 0xF6, x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0x36);
    x2_menuDrawShortOutlineFrame(x + 4, y + 5, 0xEE, 0x1B);
    x2_menuDrawShortOutlineFrame(x + 4, y + 0x22, 0xEE, x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0xF);
    x2_textDrawSegment(x + 0x40, y + 8, x2_menuMainTxdEntry(BATTLE_RESULT_TXD_HEADING), 0);
    x2_textDrawSegment(x + 0x40, y + 8, x2_battleResultHeadingStyleText, 0);

    for (; i < x2_battleResultEntryCount; i++) {
        itemText = 0;
        switch (x2_battleResultEntries[i].category) {
        case 1: itemText = x2_hitActionTextGet(x2_battleResultEntries[i].id, 0); break;
        case 2: itemText = x2_itemTextGet(x2_battleResultEntries[i].id, 0); break;
        case 3: itemText = x2_dataBoxCategory3TextGet(x2_battleResultEntries[i].id, 0); break;
        case 4: itemText = x2_dataBoxCategory4TextGet(x2_battleResultEntries[i].id, 0); break;
        }
        if (itemText != 0) {
            x2_textDrawSegment(x + 0x14, y + i * RESULT_ROW_HEIGHT + 0x2A, itemText, 0);
        }
        sprintf(countText, x2_battleResultCountFormat, x2_battleResultEntries[i].count,
                x2_menuMainTxdEntry(BATTLE_RESULT_TXD_COUNT_UNIT));
        x2_textDrawSegment(x + 0xB6, y + i * RESULT_ROW_HEIGHT + 0x2A, countText, 0);
        if (x2_battleResultEntries[i].highlight != 0) {
            highlighted = 1;
            x2_fontObjSetColor(RESULT_SHADOW_COLOUR);
            x2_menuDrawCell(0xC8, x + 0xE7, y + i * RESULT_ROW_HEIGHT + 0x2D, 4);
            x2_fontObjSetColor(RESULT_FILL_COLOUR);
            x2_menuDrawCell(0xC8, x + 0xE6, y + i * RESULT_ROW_HEIGHT + 0x2A, 4);
            x2_fontObjResetColor();
        }
    }
    if (highlighted != 0) {
        x -= 0x20;
        x2_panelDrawNineSlice(x2_menuPanelFrame, x, y + x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0x40, 0x136, 0x25);
        x2_menuDrawShortOutlineFrame(x + 4, y + x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0x45, 0x12E, 0x1B);
        x2_fontObjSetColor(RESULT_SHADOW_COLOUR);
        x2_menuDrawCell(0xC8, x + 0xD, y + x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0x4B, 4);
        x2_fontObjSetColor(RESULT_FILL_COLOUR);
        x2_menuDrawCell(0xC8, x + 0xC, y + x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0x48, 4);
        x2_fontObjResetColor();
        x2_textDrawSegment(x + 0x18, y + x2_battleResultEntryCount * RESULT_ROW_HEIGHT + 0x48, x2_menuMainTxdEntry(0xE7), 0);
    }
}

/* Result screen: RESULT and ClearTime labels, clear time split into minutes and seconds. */
void x2_battleResultDrawScreen(void) {
    int clearFrames;
    int clearSeconds;
    int minutes;
    int state;
    int rows;
    int emptyRows;
    int rowX;
    int rowY;
    int i;
    int tally;

    x2_fontObjResetAndBuild();
    x2_textDrawSegment(0, 0, x2_battleResultTextSetup, 0);
    /* PORT: the banner with the screen's title hugs the left edge, the button hint keeps to the right one: on a wider
     * picture they keep their distances to its edges, the panels of the results stay together in the middle. */
    x2_frame_anchor_set(ZR_ANCHOR_LEFT);
    x2_panelDrawNineSlice(x2_menuPanelFrame, 4, 8, 84, 37);
    x2_menuDrawShortOutlineFrame(8, 13, 76, 27);
    x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x2_panelDrawNineSlice(x2_menuPanelFrame, 155, 20, 201, 37);
    x2_menuDrawShortOutlineFrame(159, 25, 193, 27);
    x2_fontObjSetColor(0x3F80000080808080ULL);
    x2_frame_anchor_set(ZR_ANCHOR_LEFT);
    x2_textDrawShadow(18, 19, x2_battleResultTitle, 0xFE00ULL << 46);
    x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x2_textDrawShadow(167, 31, x2_text(X2_TEXT_MAIN_BATTLE_RESULT_CLEAR_TIME_LABEL), 0xFE00ULL << 46);
    x2_textDrawShadow(247, 31, x2_text(X2_TEXT_MAIN_BATTLE_RESULT_TIME_TEMPLATE), 0xFE00ULL << 46);
    clearFrames = x2_battleResultClearFrames;
    if (clearFrames > BATTLE_RESULT_CLEAR_TIME_CAP) {
        clearFrames = BATTLE_RESULT_CLEAR_TIME_CAP;
    }
    clearSeconds = clearFrames / BATTLE_RESULT_FRAMES_PER_SECOND;
    x2_textDrawDecimalShadowZero(325, 31, clearSeconds % 60, 2, 0);
    minutes = clearSeconds / 60;
    x2_textDrawDecimalShadowZero(293, 31, minutes % 60, 2, 0);
    x2_textDrawDecimalShadow(261, 31, minutes / 60, 2, 0);
    x2_fontObjResetColor();

    state = x2_battleResultState;
    if (state >= BATTLE_RESULT_STATE_ENTRY_LIST) {
        if (x2_battleResultCdServiceResult == 0) {
            x2_frame_anchor_set(ZR_ANCHOR_RIGHT);
            x2_menuDrawKindIcon(414, 410, 3);
            x2_textDrawSegment(434, 410, x2_menuMainTxdEntry(232), 0);
            x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
        }
        x2_battleResultDrawEntries(133, 140);
        return;
    }

    rows = 3;
    if (x2_battleResultMemberCount < 4) {
        rows = x2_battleResultMemberCount;
    }
    tally = state != 0 ? x2_battleResultStateTimer : 0;
    if (state == BATTLE_RESULT_STATE_SUMMARY) {
        x2_frame_anchor_set(ZR_ANCHOR_RIGHT);
        if (x2_battleResultEntryCount == 0) {
            if (x2_battleResultCdServiceResult == 0) {
                x2_menuDrawKindIcon(414, 410, 3);
                x2_textDrawSegment(434, 410, x2_menuMainTxdEntry(232), 0);
            }
        } else {
            x2_menuDrawKindIcon(414, 410, 3);
            x2_textDrawSegment(434, 410, x2_menuMainTxdEntry(233), 0);
        }
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }
    i = 0;
    if (rows > 0) {
        emptyRows = 3 - rows;
        rowX = 11 * emptyRows + 47;
        rowY = 48 * emptyRows + 64;
        for (; i < rows; i++) {
            x2_battleResultDrawRow(rowX, rowY, i, tally);
            rowX += 22;
            rowY += 111;
        }
    }
}

/* Tail call to the result screen (battleResultDrawScreen). */
void x2_battleResultDrawCallback(void) {
    x2_battleResultDrawScreen();
}

/* Builds the 16-byte entry records at battleResultEntries from the table at a0 (count at +0x4C). */
void x2_battleResultBuildEntries(struct BattleResult *result) {
    int entryCount = 0;
    int i;
    int j;

    for (i = 0; i < result->count; i++) {
        int found = 0;

        for (j = 0; j < entryCount; j++) {
            if (x2_battleResultEntries[j].category == result->categories[i] &&
                x2_battleResultEntries[j].id == result->ids[i]) {
                x2_battleResultEntries[j].count++;
                found = 1;
                break;
            }
        }
        if (!found) {
            x2_battleResultEntries[entryCount].category = result->categories[i];
            x2_battleResultEntries[entryCount].id = result->ids[i];
            x2_battleResultEntries[entryCount].count = 1;
            entryCount++;
        }
    }
    x2_battleResultEntryCount = entryCount;
    for (i = 0; i < x2_battleResultEntryCount; i++) {
        if (x2_battleResultEntries[i].count + x2_dataBoxChk(x2_battleResultEntries[i].category, x2_battleResultEntries[i].id) >=
            100) {
            x2_battleResultEntries[i].highlight = 1;
        }
    }
}

#include "main/pad.h"
#include "main/sound_driver.h"
#include "main/xgl_cd_arena.h"
#include "main/xgl_tick.h"
#include "main/xgl_thread.h"
#include "main/step_loop.h"
#include "main/xgl_pad.h"

/* Views of the structures the scene loop reads; each keeps only the members it uses. */

/* Scene loop: clears the environment, builds the entries, runs frames until done. */
void x2_battleResultScene(int mode) {
    BattleUnit **snapshots;
    int slotCount;
    int i;
    BattleUnit *slot;
    PartyMember *member;
    struct BattleResultRow *rec;
    int bonusTotal;
    int scoreTotal;
    int exitRequested;
    PadRecord *pad;
    int stateTimer;

    i = 0;
    exitRequested = 0;
    x2_xglCdArenaOpen(0, 0);
    x2_ClearEnv.value.color_r = 0;
    x2_ClearEnv.value.color_g = 0;
    x2_ClearEnv.value.color_b = 0;
    x2_ClearEnv.value.color_a = 0;
    x2_xglRenderClearFrame();
    x2_xglSleep();
    x2_battleResultClearFrames = x2_ov01SceneFrameCount();

    x2_battleResultEntries = x2_xglCdSectorAlloc(128);
    memset(x2_battleResultEntries, 0, 128);
    x2_battleResultRows = x2_xglCdSectorAlloc(280);
    memset(x2_battleResultRows, 0, 280);
    x2_battleResultStats = x2_xglCdSectorAlloc(64);
    memset(x2_battleResultStats, 0, 64);

    x2_battleResultMemberCount = x2_ptGroupCount();
    slotCount = x2_partySnapshotGet(&snapshots);
    if (slotCount < x2_battleResultMemberCount) {
        x2_battleResultMemberCount = slotCount;
    }

    if (x2_battleResultMemberCount > 0) {
        i = 0;
        do {
            slot = snapshots[i];
            if (slot != 0) {
                member = x2_ptFindRecord(slot->stats->key);
                if (member != 0) {
                    int (*table)[4] = x2_battleResultStats;
                    table[0][i] = member->limits->next_level_exp;
                    table[1][i] = member->limits->classPoints;
                    table[2][i] = member->limits->skillPoints;
                    table[3][i] = member->limits->total_exp;
                }
            }
            i++;
        } while (i < x2_battleResultMemberCount);
    }

    x2_battleResultBuildEntries(x2_monsGainPtrGet());
    x2_calcResult(x2_battleResultRows);

    if (x2_battleResultMemberCount != 0) {
        bonusTotal = 0;
        x2_battleResultScoreMax = 0;
        scoreTotal = 0;
        if (x2_battleResultMemberCount > 0) {
            rec = x2_battleResultRows;
            i = x2_battleResultMemberCount;
            do {
                bonusTotal += rec->levelGain;
                if (x2_battleResultScoreMax < rec->expGain) {
                    x2_battleResultScoreMax = rec->expGain;
                }
                if (x2_battleResultScoreMax < rec->skillPointsGain) {
                    x2_battleResultScoreMax = rec->skillPointsGain;
                }
                if (x2_battleResultScoreMax < rec->classPointsGain) {
                    x2_battleResultScoreMax = rec->classPointsGain;
                }
                scoreTotal += rec->expGain + rec->skillPointsGain + rec->classPointsGain;
                rec++;
                i--;
            } while (i != 0);
        }

        i = 0;
        x2_fontObjLoadTexture(0);
        x2_fontObjLoadTexture(3);
        x2_bgLayerLoadAll();
        x2_xglCdWaitIdle();
        x2_bgLayerCameraSetup();
        x2_GameResourceWorkReload();
        x2_fadeStartIn(16);
        x2_xglPadSetRepeat(0, PAD_CIRCLE, 8, 1);
        x2_pxyTickScaleDoubleOverride(1);
        x2_battleResultState = BATTLE_RESULT_STATE_COUNT_UP;
        x2_battleResultStateTimer = 0;
        if (x2_battleResultScoreMax <= 0) {
            x2_battleResultScoreMax = 1;
        }

        pad = &x2_PadData[0];
        while (1) {
            /* PORT: a frame without the start of a logic frame draws the screen again (main/step_loop.h). */
            if (!x2_StepLoopFrameBegin()) {
                x2_StepLoopDrawRun(x2_battleResultDrawCallback);
                continue;
            }
            x2_battleResultCdServiceResult = (signed char)x2_xglCdServiceIfPending();
            if (((pad->directionPressed & PAD_START) != 0 &&
                 (pad->held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) ||
                (x2_gameWork.control & CONTROL_SOFT_RESET) != 0) {
                x2_gameWork.control |= CONTROL_SOFT_RESET;
                x2_soundSlotsRestart();
                x2_soundSlotReopen(0);
                break;
            }
            if (exitRequested != 0) {
                x2_soundSlotSetVolume(0, 0, 8);
                x2_seVoiceStartDefault(0x01000002);
                break;
            }

            switch (x2_battleResultState) {
            case BATTLE_RESULT_STATE_COUNT_UP:
                stateTimer = x2_battleResultStateTimer + 1;
                x2_battleResultStateTimer = stateTimer;
                if (stateTimer >= BATTLE_RESULT_COUNT_FRAMES || (pad->released & PAD_CIRCLE) != 0 ||
                    (pad->heldAndPressed & 0x2000200000ULL) == 0x2000000000ULL) {
                    x2_battleResultState = BATTLE_RESULT_STATE_TALLY;
                    x2_battleResultStateTimer = 0;
                    if (scoreTotal != 0) {
                        x2_seVoiceStartDefault(0x0100000A);
                    }
                }
                break;
            case BATTLE_RESULT_STATE_TALLY:
                x2_battleResultStateTimer += 1;
                if ((pad->held & PAD_CIRCLE) != 0) {
                    x2_battleResultStateTimer = x2_battleResultStateTimer + (x2_battleResultScoreMax >> 5) + 1;
                }
                if (x2_battleResultScoreMax < x2_battleResultStateTimer) {
                    x2_battleResultStateTimer = x2_battleResultScoreMax;
                    x2_battleResultState = BATTLE_RESULT_STATE_SUMMARY;
                }
                if (scoreTotal != 0 && (x2_xglTickGet() & 3) == 0) {
                    x2_seVoiceStartDefault(0x0100000A);
                }
                break;
            case BATTLE_RESULT_STATE_SUMMARY:
                if ((pad->directionPressed & PAD_CIRCLE) != 0 || i >= 30) {
                    if (x2_battleResultEntryCount == 0) {
                        exitRequested = 1;
                    } else {
                        x2_battleResultState = BATTLE_RESULT_STATE_ENTRY_LIST;
                        x2_battleResultStateTimer = 0;
                        x2_seVoiceStartDefault(0x01000002);
                    }
                } else {
                    i = (pad->held & PAD_CIRCLE) != 0 ? i + 1 : 0;
                }
                if (bonusTotal != 0) {
                    bonusTotal = 0;
                    x2_seVoiceStartDefault(0x01000009);
                    x2_seVoiceStartDefault(0x01000009);
                    x2_seVoiceStartDefault(0x01000009);
                }
                break;
            case BATTLE_RESULT_STATE_ENTRY_LIST:
                if ((pad->pressed & PAD_CIRCLE) != 0) {
                    exitRequested = 1;
                } else if ((pad->repeated & PAD_CIRCLE) != 0) {
                    x2_battleResultStateTimer = x2_battleResultStateTimer + 1;
                    exitRequested = 0;
                    if (x2_battleResultStateTimer >= 16) {
                        exitRequested = 1;
                    }
                }
                break;
            }

            x2_XenoActorSetFlagAll(2);
            x2_bgLayerClearAllFlags();
            x2_StepLoopQueueDraw(x2_battleResultDrawCallback);
            x2_XenoActorDoit();
            x2_XenoActorDisp();
            x2_xglTickAdvance();
            x2_StepLoopDrawLogic(x2_battleResultDrawCallback);
            x2_StepLoopFrameEnd();
        }

        x2_xglPadSetRepeat(0, PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT | PAD_L1 | PAD_R1, 8, 1);
        if ((x2_gameWork.control & CONTROL_SOFT_RESET) == 0) {
            x2_fadeStartOut(15);
            for (i = 0; i < 16; i++) {
                /* PORT: as the loop above. */
                if (!x2_StepLoopFrameBegin()) {
                    x2_StepLoopDrawRun(x2_battleResultDrawCallback);
                    i--;
                    continue;
                }
                x2_XenoActorSetFlagAll(2);
                x2_bgLayerClearAllFlags();
                x2_StepLoopQueueDraw(x2_battleResultDrawCallback);
                x2_XenoActorDoit();
                x2_XenoActorDisp();
                x2_xglTickAdvance();
                x2_StepLoopDrawLogic(x2_battleResultDrawCallback);
                x2_StepLoopFrameEnd();
            }
        }
        x2_StepLoopLeave();
        x2_calcDeadReset();
        x2_bgLayerResetState();
        x2_bgLayerRelease();
        x2_xglCdArenaClose();
        x2_pxyTickScaleDoubleOverride(0);
        if ((x2_gameWork.control & CONTROL_SOFT_RESET) == 0) {
            x2_GameResArenaRelease();
            x2_fadeReset();
            x2_fadeStartIn(30);
        }
    }
}

const unsigned char x2_battleResultHeadingStyleText[16] = "$han1;$prop1;";
const unsigned char x2_battleResultTextSetup[64] = "$init;$bg2;$shadow+1,+3,000000;$zoom13;$han1;$prop1;$colc0c0c0;";
int x2_battleResultState = 0;
int x2_battleResultStateTimer = 0;
int x2_battleResultScoreMax = 0;
int x2_battleResultMemberCount = 0;
struct BattleResultRow *x2_battleResultRows = 0;
struct BattleResultEntry *x2_battleResultEntries = 0;
int x2_battleResultEntryCount = 0;
int (*x2_battleResultStats)[4] = 0;
int x2_battleResultClearFrames = 0;
signed char x2_battleResultCdServiceResult = 0;
char x2_explanationLabelText[16] = X2_TEXT_ARRAY(X2_TEXT_MAIN_EXPLANATION_LABEL_TEXT);
unsigned char x2_battleResultScoreDashes[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_BATTLE_RESULT_SCORE_DASHES);
unsigned char x2_battleResultSignedDashes[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_BATTLE_RESULT_SIGNED_DASHES);
const char x2_battleResultCountFormat[8] = "%d%s";
unsigned char x2_battleResultTitle[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_BATTLE_RESULT_TITLE);
char x2_statusLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_STATUS_LABEL_TEXT);
char x2_emptyLabelText[8] = {0};
char x2_wEtherLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_W_ETHER_LABEL_TEXT);
char x2_specialLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_SPECIAL_LABEL_TEXT);
char x2_doubleLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_DOUBLE_LABEL_TEXT);

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_ARRAY_CELL(x2_explanationLabelText, X2_TEXT_MAIN_EXPLANATION_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_battleResultScoreDashes, X2_TEXT_MAIN_BATTLE_RESULT_SCORE_DASHES),
    X2_TEXT_ARRAY_CELL(x2_battleResultSignedDashes, X2_TEXT_MAIN_BATTLE_RESULT_SIGNED_DASHES),
    X2_TEXT_ARRAY_CELL(x2_battleResultTitle, X2_TEXT_MAIN_BATTLE_RESULT_TITLE),
    X2_TEXT_ARRAY_CELL(x2_statusLabelText, X2_TEXT_MAIN_STATUS_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_wEtherLabelText, X2_TEXT_MAIN_W_ETHER_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_specialLabelText, X2_TEXT_MAIN_SPECIAL_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_doubleLabelText, X2_TEXT_MAIN_DOUBLE_LABEL_TEXT),
};
X2_TEXT_CELLS(x2_text_cells)
