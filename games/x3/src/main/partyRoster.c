#include "common.h"
#include "main/menuStatusWindows.h"
#include "shared.h"
#include "main/sheetFrame.h"
#include "main/partyRoster.h"
#include "main/mcSaveImage.h"
#include "main/sound_driver.h"
#include "main/padStatus.h"
#include "main/fontQueue.h"
#include "main/fontWidth.h"
#include "main/gameLoopRuntime.h"
#include "main/systemMessageTable.h"

/* Starts the Yes/No prompt: title text, box width (widened to the text width + 0x30), selection state = stepDelta > 0,
   the other answer's highlight at 0x80, fade-in 0 and phase 0x80 (as choicePromptInitNoText). */
void x3_choicePromptInit(ChoicePrompt *gauge, const char *text, s32 stepDelta, s32 width) {
    s32 isPositive;
    s32 textWidth;
    isPositive = stepDelta > 0;
    gauge->text = text;
    gauge->fadeOut = 0x80;
    gauge->state = isPositive;
    gauge->firstAnswerWeight = (1 - isPositive) << 7;
    gauge->width = width;
    gauge->fadeIn = 0;
    if (text != 0) {
        textWidth = x3_xglFontGetFormattedWidth(text) + 0x30;
        if (gauge->width < textWidth) {
            gauge->width = textWidth;
        }
    }
}

/* Starts the Yes/No prompt without title text (choicePromptInit minus the text): fade-out level 0x80, state 1 when
   stepDelta is positive, fadeIn 0, first answer highlight weight 0x80 when it is not positive. */
void x3_choicePromptInitNoText(ChoicePrompt *gauge, s32 stepDelta) {
    s32 isPositive;
    isPositive = stepDelta > 0;
    gauge->fadeOut = 0x80;
    gauge->state = isPositive;
    gauge->fadeIn = 0;
    gauge->firstAnswerWeight = (1 - isPositive) << 7;
}

/* Pressed pad bits that toggle the prompt's selection (up and down in the pad's bit order). */
#define CHOICE_PROMPT_TOGGLE_BUTTONS 0x5000

/* Signed as in the other TUs (choicePromptUpdate loads it with lb at 0x002214C4); choicePromptClose reads it
   through a u8 cast, since without it the gate differed at 0x00221587 (lb instead of the original lbu). */
extern s8 x3_gVsyncsPerFrame;

s32 x3_menuPadCancelPressed(void);
s32 x3_menuPadConfirmPressed(void);

/* Steps the Yes/No prompt one frame. While active, confirm selects the second answer and returns 1, cancel returns
   1, and pad bits 0x5000 toggle the selection with a sound. Then the fade-in, the phase and the highlight of the
   other answer move by gVsyncsPerFrame * 0x10. */
s32 x3_choicePromptUpdate(ChoicePrompt *gauge, s32 active) {
    s32 decided;
    s32 step;
    s32 target;
    decided = 0;
    if (active) {
        if (x3_menuPadCancelPressed()) {
            gauge->state = 1;
            decided = 1;
        } else if (x3_menuPadConfirmPressed()) {
            decided = 1;
        } else if (x3_menuPadStatusGet()->pressed & CHOICE_PROMPT_TOGGLE_BUTTONS) {
            gauge->state = 1 - gauge->state;
            x3_seVoiceStartDefault(1);
        }
    }
    step = x3_gVsyncsPerFrame * 0x10;
    if (active && gauge->fadeIn >= 0) {
        gauge->fadeIn += step;
    }
    if (gauge->fadeOut != 0 && gauge->fadeOut < 0x80) {
        gauge->fadeOut -= step;
    }
    if (decided && gauge->fadeOut == 0x80) {
        gauge->fadeOut -= step;
    }
    target = (1 - gauge->state) << 7;
    if (target < gauge->firstAnswerWeight) {
        gauge->firstAnswerWeight -= step;
    }
    if (gauge->firstAnswerWeight < target) {
        gauge->firstAnswerWeight += step;
    }
    return decided;
}

/* Starts the fade out of the Yes/No prompt: while the fade-out level (flag) is at its start value 0x80, lowers it by
   gVsyncsPerFrame * 0x10. */
void x3_choicePromptClose(ChoicePrompt *gauge) {
    if (gauge->fadeOut == 0x80) {
        gauge->fadeOut = gauge->fadeOut - ((u8)x3_gVsyncsPerFrame * 0x10);
    }
}

int x3_colorModulateByte(int sourceChannel, int scaleByte);
void x3_xglFontPrintTitle(void);
void x3_xglFontPrintScaleEscape(int escapeArgument);
void x3_xglFontPrintShadowEffect(int red, int green, int blue);
void x3_xglFontPrintAlphaCommand(int alphaMode, int alphaIndex, int alpha);
void x3_xglFontSetColor(int red, int green, int blue);

/* Message ids of the two answers; ChoicePrompt.state selects the first (0) or the second (1). */
#define CHOICE_PROMPT_FIRST_ANSWER_TEXT 0x74
#define CHOICE_PROMPT_SECOND_ANSWER_TEXT 0x75

/* Draws the Yes/No prompt box at row y: box, inner panel and three separator lines, the title text, the
   highlight of the selected answer (visible) or the pulsing highlights of both answers, then the two answer
   texts with the selected one in the highlight colour. left and top are the GS x/y of the box; the fade bytes
   fadeIn and negative are read unsigned here (lbu at 0x002215D0, 0x00221860 and 0x002218D0), so their colour
   math wraps in 0..0xFF. */
void x3_choicePromptDraw(ChoicePrompt *gauge, s32 visible, s32 y) {
    FontRect rect;
    s32 alpha;
    s32 boxAlpha;
    s32 left;
    s32 top;

    alpha = x3_colorModulateByte((u8)gauge->fadeIn, gauge->fadeOut);
    if (alpha == 0) {
        return;
    }
    boxAlpha = (u8)x3_colorModulateByte(0x73, alpha);
    left = (0x100 - (gauge->width >> 1)) * 16 + 0x6FF8;
    top = (y << 4) + 0x71F8;
    rect.right = left + (u16)gauge->width * 16;
    rect.bottom = top + 0x530;
    rect.left = left;
    rect.top = top;
    x3_fontQueueColorState(((u64)boxAlpha << 24) | 0x272120);
    x3_xglFontDrawBoxBlend(&rect, 2, 0, 0);
    x3_fontQueueColorState(((u64)boxAlpha << 24) | 0x554643);
    x3_fontQueueSprite(rect.left + 0x40, rect.top + 0x40, rect.right - 0x40, rect.top + 0x1B0);
    rect.top += 0x1E0;
    x3_fontQueueColorState(((u64)(u8)alpha << 24) | 0x3C312F);
    x3_fontQueueLine(rect.left + 0x20, rect.top, rect.right - 0x20, rect.top);
    rect.top += 0x160;
    x3_fontQueueLine(rect.left + 0x20, rect.top, rect.right - 0x20, rect.top);
    rect.top += 0x160;
    x3_fontQueueLine(rect.left + 0x20, rect.top, rect.right - 0x20, rect.top);
    rect.top = top;
    x3_xglFontPrintTitle();
    x3_xglFontPrintScaleEscape(0x10);
    x3_xglFontPrintShadowEffect(0, 0, 0);
    x3_xglFontPrintAlphaCommand(0x44, 0, alpha);
    if (gauge->text) {
        x3_xglFontSetColor(0x2D, 0x2D, 0x56);
        x3_xglFontPrintIndexed(0x100 - (x3_xglFontGetFormattedWidth(gauge->text) >> 1), ((rect.top - 0x71F8) >> 4) + 4,
                            gauge->text);
    }
    if (visible) {
        x3_fontQueueColorState(((u64)(u8)x3_colorModulateByte(0x73, alpha) << 24) | 0xF98980);
        x3_highlightBarDraw(rect.left, rect.top + gauge->state * 0x160 + 0x1E0, gauge->width << 4, 0x160);
    } else {
        x3_fontQueueColorState(
            ((u64)(u8)x3_colorModulateByte(
                 x3_colorModulateByte((u8)((x3_menuPulseFastGet() >> 2) + 0x20), gauge->firstAnswerWeight), alpha)
             << 24) |
            0xE3FF5F);
        x3_highlightBarDraw(rect.left, rect.top + 0x1E0, gauge->width << 4, 0x160);
        x3_fontQueueColorState(((u64)(u8)x3_colorModulateByte(x3_colorModulateByte((u8)((x3_menuPulseFastGet() >> 2) + 0x20),
                                                                          (u8)(0x80 - gauge->firstAnswerWeight)),
                                                        alpha)
                             << 24) |
                            0xE3FF5F);
        x3_highlightBarDraw(rect.left, rect.top + 0x340, gauge->width << 4, 0x160);
    }
    if (gauge->state == 0) {
        if (visible) {
            x3_xglFontSetColor(0x40, 0x44, 0x7C);
        } else {
            x3_xglFontSetColor(0x5D, 0x7B, 0x76);
        }
    } else {
        x3_xglFontSetColor(0x62, 0x62, 0x62);
    }
    x3_xglFontPrintIndexed(0x100 - (x3_xglFontGetFormattedWidth(x3_messageTextGet(CHOICE_PROMPT_FIRST_ANSWER_TEXT)) >> 1),
                        ((rect.top - 0x71F8) >> 4) + 0x1E, x3_messageTextGet(CHOICE_PROMPT_FIRST_ANSWER_TEXT));
    if (gauge->state == 1) {
        if (visible) {
            x3_xglFontSetColor(0x40, 0x44, 0x7C);
        } else {
            x3_xglFontSetColor(0x5D, 0x7B, 0x76);
        }
    } else {
        x3_xglFontSetColor(0x62, 0x62, 0x62);
    }
    x3_xglFontPrintIndexed(0x100 - (x3_xglFontGetFormattedWidth(x3_messageTextGet(CHOICE_PROMPT_SECOND_ANSWER_TEXT)) >> 1),
                        ((rect.top - 0x71F8) >> 4) + 0x34, x3_messageTextGet(CHOICE_PROMPT_SECOND_ANSWER_TEXT));
}

void x3_drawEntryReset(void *drawEntry);
void x3_drawEntrySetLength(void *drawEntry, s32 spriteIndex);
void x3_drawEntrySetFlag(void *drawEntry, s8 drawFlag);
void x3_drawEntrySetAlpha(void *drawEntry, s32 alpha);

/* Resets the scroll bar of the save file list: its draw entry, then shownPosition (previousCursor) to 0, scrollLimit
   (cursor) to the given limit, position to 0. */
void x3_mcFileListScrollInit(McFileList *fileList, s32 position, s32 cursor) {
    x3_drawEntryReset(fileList);
    x3_drawEntrySetLength(fileList, position);
    x3_drawEntrySetFlag(fileList, 1);
    x3_drawEntrySetAlpha(fileList, 0x80);
    fileList->shownPosition = 0;
    fileList->scrollLimit = cursor;
    fileList->position = 0;
}

/* Adds delta to the scroll position of the save file list: a result above the scroll limit (cursor) is stored as the
 * limit, a negative one as 0. */
void x3_mcFileListScrollAdd(McFileList *fileList, s16 delta) {
    int unclampedValue;
    s16 truncatedValue;
    unclampedValue = delta + fileList->position;
    truncatedValue = unclampedValue;
    fileList->position = unclampedValue;
    if (fileList->scrollLimit < truncatedValue) {
        fileList->position = fileList->scrollLimit;
        return;
    }
    if (truncatedValue < 0) {
        fileList->position = 0;
    }
}

/* DrawEntry has no shared header: the list passes its leading DrawEntry as a pointer. */
void x3_drawEntrySetScale(void *drawEntry, s32 scale);

/* Steps the shown position (previousCursor) toward position by step (straight to it when closer than step) and sets the
   bar's scale to previousCursor * spriteOffset / cursor. */
void x3_mcFileListScrollStep(McFileList *fileList, u16 step) {
    if (((s16)fileList->position - fileList->shownPosition < 0
             ? fileList->shownPosition - (s16)fileList->position
             : (s16)fileList->position - fileList->shownPosition) < step) {
        fileList->shownPosition = fileList->position;
    } else if (fileList->shownPosition < (s16)fileList->position) {
        fileList->shownPosition += step;
    } else {
        fileList->shownPosition -= step;
    }
    x3_drawEntrySetScale(fileList, (f32)fileList->shownPosition * fileList->spriteOffset / (f32)fileList->scrollLimit);
}

void x3_drawEntrySetPosition(void *drawEntry, s32 x, s32 y);
void x3_hudGaugeBarDraw(void *drawEntry);

/* Positions a draw entry (drawEntrySetPosition) at (x, y) and draws it as a gauge bar (hudGaugeBarDraw). The draw
   entry is passed as a pointer: the original handed the address through a 32-bit argument. */
void x3_gaugeBarDrawAt(void *drawEntry, s32 x, s32 y) {
    x3_drawEntrySetPosition(drawEntry, x, y);
    x3_hudGaugeBarDraw(drawEntry);
}

/* Sets the frame sheet cell's colour mask to 0xE3FF5F with the given alpha in the top byte. alpha is 64-bit: with an
   s32 or u8 parameter the compiler drops the original's andi/dsll/dsra32 steps, and a (u8) cast in place of the mask
   makes the function 8 bytes longer. */
void x3_sheetFrameSetCellAlpha(TiFrameSheet *sheet, s32 index, u64 alpha) {
    x3_sheetFrameDrawHighlight(sheet, index, (s32)(((alpha & 0xFF) << 24) | 0xE3FF5F));
}

extern u8 x3_gEpisodeTwoBonusFlag;

void x3_xglClockRead(XglClock *clock);
unsigned int x3_xglClockDayTime2UInt(XglClock *clock_time);

/* New-game reset: clears the roster table, the play-state header and the save image regions, stamps the
   start time and writes the per-character defaults. */
void x3_newGameStateReset(void) {
    memset(&x3_gBattleRosterTable, 0, sizeof(x3_gBattleRosterTable));
    memset(&x3_gSaveGameHeader, 0, sizeof(x3_gSaveGameHeader));
    x3_xglClockRead(&x3_gSaveImage.newGameClock);
    x3_gSaveGameHeader.startTime = x3_xglClockDayTime2UInt(&x3_gSaveImage.newGameClock);
    x3_gBattleRosterTable.characters[1].newGameDefaults[0] = 1;
    x3_gBattleRosterTable.characters[2].newGameDefaults[0] = 0xC;
    x3_gBattleRosterTable.characters[3].newGameDefaults[0] = 0x1B;
    x3_gBattleRosterTable.characters[4].newGameDefaults[0] = 0x25;
    x3_gBattleRosterTable.characters[5].newGameDefaults[0] = 0x34;
    x3_gBattleRosterTable.characters[6].newGameDefaults[0] = 0x41;
    x3_gBattleRosterTable.characters[7].newGameDefaults[0] = 0x51;
    x3_gBattleRosterTable.characters[8].newGameDefaults[0] = 0x61;
    x3_gBattleRosterTable.characters[9].newGameDefaults[0] = 0x62;
    x3_gBattleRosterTable.characters[10].newGameDefaults[0] = 0x63;
    x3_gBattleRosterTable.characters[13].newGameDefaults[0] = 0x6E;
    x3_gBattleRosterTable.characters[13].newGameDefaults[1] = 0x6C;
    x3_gBattleRosterTable.characters[14].newGameDefaults[0] = 0x7E;
    x3_gBattleRosterTable.characters[14].newGameDefaults[1] = 0x80;
    x3_gBattleRosterTable.characters[15].newGameDefaults[0] = 0x8E;
    x3_gBattleRosterTable.characters[15].newGameDefaults[1] = 0x8F;
    x3_gBattleRosterTable.characters[16].newGameDefaults[0] = 0x9E;
    x3_gBattleRosterTable.characters[16].newGameDefaults[1] = 0;
    memset(&x3_gSaveImage.optionImage, 0, sizeof(x3_gSaveImage.optionImage));
    memset(x3_gSaveImage.newGameClearedRegion157C, 0, sizeof(x3_gSaveImage.newGameClearedRegion157C));
    memset(x3_gSaveImage.newGameClearedRegion146D, 0, sizeof(x3_gSaveImage.newGameClearedRegion146D));
    memset(x3_gSaveImage.newGameClearedRegion147C, 0, sizeof(x3_gSaveImage.newGameClearedRegion147C));
    x3_xglMcAgedEntriesReset();
    if (x3_gEpisodeTwoBonusFlag) {
        x3_itemCountSet(2, 0x4D, 1);
    }
    x3_gSaveGameHeader.fileIndex = -1;
    x3_gSaveImage.saveCount = 0;
    x3_gSaveImage.map1DB0SaveCount = 0;
    x3_gSaveImage.newGameClearedFlag4A = 0;
    x3_gSaveImage.clearMark = 0;
    memset(x3_gSaveImage.newGameClearedRegion1330, 0, sizeof(x3_gSaveImage.newGameClearedRegion1330));
}

/* Returns roster rosterIndex (0 or 1) of the battle roster pair. */
BattleRoster *x3_battleRosterGet(s32 rosterIndex) {
    return &x3_gBattleRosterTable.rosterPair.rosters[rosterIndex];
}

/* Number of entry ids in roster rosterIndex. */
s32 x3_battleRosterEntryIdCountGet(s32 rosterIndex) {
    return x3_gBattleRosterTable.rosterPair.rosters[rosterIndex].entryIdCount;
}

/* Entry id number entryIdIndex of roster rosterIndex, or 0 when the index is past the roster's count. */
s32 x3_battleRosterEntryIdGet(s32 entryIdIndex, s32 rosterIndex) {
    if (!(entryIdIndex < x3_battleRosterEntryIdCountGet(rosterIndex))) {
        return 0;
    }
    if (entryIdIndex < 0) {
        /* B38: a roster entry id read at a negative index (ptSetLeader with an id the roster lacks) read the byte before the list */
        return 0;
    }
    return x3_gBattleRosterTable.rosterPair.rosters[rosterIndex].entryIds[entryIdIndex];
}

/* Entry id under the cursor of roster rosterIndex. */
s32 x3_battleRosterCursorEntryIdGet(s32 rosterIndex) {
    return x3_battleRosterEntryIdGet(x3_gBattleRosterTable.rosterPair.rosters[rosterIndex].cursor, rosterIndex);
}

/* Number of entry ids in the current roster. */
s32 x3_battleCurrentRosterEntryCountGet(void) {
    return x3_gBattleRosterTable.rosterPair.rosters[x3_gBattleRosterTable.currentRosterIndex].entryIdCount;
}

/* Entry id number entryIdIndex of the current roster (no range check). */
s32 x3_battleCurrentRosterEntryIdGet(s32 entryIdIndex) {
    if (entryIdIndex < 0 || entryIdIndex >= (s32)sizeof(x3_gBattleRosterTable.rosterPair.rosters[0].entryIds)) {
        /* B38: the current roster read past its list of entry ids */
        return 0;
    }
    return x3_gBattleRosterTable.rosterPair.rosters[x3_gBattleRosterTable.currentRosterIndex].entryIds[entryIdIndex];
}

/* Entry id under the cursor of the current roster. */
s32 x3_battleCurrentRosterCursorEntryIdGet(void) {
    return x3_battleRosterEntryIdGet(x3_gBattleRosterTable.rosterPair.rosters[x3_gBattleRosterTable.currentRosterIndex].cursor,
                                  x3_gBattleRosterTable.currentRosterIndex);
}

/* Returns 1 when entryId is in its roster (roster 0 below BATTLE_ROSTER1_FIRST_ENTRY_ID, else roster 1), else 0. */
s32 x3_battleRosterHasEntryId(s32 entryId) {
    BattleRoster *roster;
    s32 index;
    roster = (entryId < BATTLE_ROSTER1_FIRST_ENTRY_ID) ? &x3_gBattleRosterTable.rosterPair.rosters[0]
                                                       : &x3_gBattleRosterTable.rosterPair.rosters[1];
    for (index = 0; index < roster->entryIdCount; index++) {
        if (roster->entryIds[index] == entryId) {
            return 1;
        }
    }
    return 0;
}

/* Selects the current roster (0 or 1). */
void x3_battleCurrentRosterIndexSet(s32 rosterIndex) {
    x3_gBattleRosterTable.currentRosterIndex = rosterIndex;
    x3_gBattleRosterTable.currentRosterIndex %= 2;
}

/* Entry id capacities of the two rosters (BattleRoster.entryIds has room for more; these are the limits the game
   enforces when adding). */
#define BATTLE_ROSTER0_ENTRY_ID_CAPACITY 7
#define BATTLE_ROSTER1_ENTRY_ID_CAPACITY 4

/* Appends entryId to its roster (roster 1 from BATTLE_ROSTER1_FIRST_ENTRY_ID on, else roster 0) when the roster does
   not hold it yet and still has room, and sets the id's bit in the table's entry mask. */
void x3_battleRosterEntryIdAdd(s32 entryId) {
    BattleRoster *roster;
    s32 rosterIndex;
    s32 mask;
    s32 count;
    if (x3_battleRosterHasEntryId(entryId) != 0) {
        return;
    }
    rosterIndex = entryId >= BATTLE_ROSTER1_FIRST_ENTRY_ID;
    roster = x3_battleRosterGet(rosterIndex);
    /* The console shift uses the low five bits of the count, as written here. */
    mask = 1 << (entryId & 31);
    count = roster->entryIdCount;
    if (rosterIndex != 0 ? count >= BATTLE_ROSTER1_ENTRY_ID_CAPACITY : count >= BATTLE_ROSTER0_ENTRY_ID_CAPACITY) {
        return;
    }
    roster->entryIds[count] = entryId;
    roster->entryIdCount++;
    x3_gBattleRosterTable.entryMask |= mask;
}

/* Removes entry id from its roster: later entries move down one slot and the cursor follows its entry
   (a cursor on the removed entry goes back to 0). */
void x3_battleRosterEntryIdRemove(s32 entryId) {
    BattleRoster *roster;
    s32 index;
    roster = (entryId < BATTLE_ROSTER1_FIRST_ENTRY_ID) ? &x3_gBattleRosterTable.rosterPair.rosters[0]
                                                       : &x3_gBattleRosterTable.rosterPair.rosters[1];
    for (index = 0; index < roster->entryIdCount; index++) {
        if (roster->entryIds[index] == entryId) {
            if (roster->cursor == index) {
                roster->cursor = 0;
            }
            for (index++; index < roster->entryIdCount; index++) {
                if (roster->cursor == index) {
                    roster->cursor = index - 1;
                }
                roster->entryIds[index - 1] = roster->entryIds[index];
            }
            roster->entryIdCount--;
            return;
        }
    }
}

/* Empties both rosters: entry counts and cursors back to 0. */
void x3_battleRosterPairReset(void) {
    x3_gBattleRosterTable.rosterPair.rosters[0].entryIdCount = 0;
    x3_gBattleRosterTable.rosterPair.rosters[1].entryIdCount = 0;
    x3_gBattleRosterTable.rosterPair.rosters[0].cursor = 0;
    x3_gBattleRosterTable.rosterPair.rosters[1].cursor = 0;
}

/* Swaps entries indexA and indexB of a roster. When both swapped indices are below 3, a cursor on either index is
   moved through battleRosterCursorSet. For roster 0, if the cursor's entry id is at least the limit, scans indices
   0..2 and selects the first whose getter result is below it; an index past the count reads as 0 and also
   qualifies.
   value holds the entry count, then the swapped entry id, then the cursor. Plain form tried: three locals entryCount,
   swappedEntryId and cursor; the compiler then keeps the count in $3 and the swapped ids in $4/$5 instead of all
   three in $6, and the function no longer matches. */
void x3_battleRosterEntrySwap(s32 indexA, s32 indexB, s32 rosterIndex) {
    s32 value;
    s32 index;
    s32 entryId;
    BattleRoster *roster;
    if (indexA < 0 || indexB < 0) {
        /* B38: an entry swap at index -1 (an id the roster could not take) wrote the byte before the list */
        return;
    }
    value = x3_battleRosterEntryIdCountGet(rosterIndex);
    if (!(indexA < value)) {
        return;
    }
    if (!(indexB < value)) {
        return;
    }
    roster = x3_battleRosterGet(rosterIndex);
    value = roster->entryIds[indexA];
    roster->entryIds[indexA] = roster->entryIds[indexB];
    roster->entryIds[indexB] = value;
    if ((indexA < BATTLE_ROSTER_CURSOR_ENTRY_COUNT) && (indexB < BATTLE_ROSTER_CURSOR_ENTRY_COUNT)) {
        value = x3_gBattleRosterTable.rosterPair.rosters[rosterIndex].cursor;
        if (value == indexA) {
            x3_battleRosterCursorSet(indexB, rosterIndex);
        } else if (value == indexB) {
            x3_battleRosterCursorSet(indexA, rosterIndex);
        }
    }
    if (rosterIndex == 0) {
        if (x3_battleRosterCursorEntryIdGet(0) >= BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT) {
            for (index = 0; index < BATTLE_ROSTER_CURSOR_ENTRY_COUNT; index++) {
                entryId = x3_battleRosterEntryIdGet(index, 0);
                if (entryId < BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT) {
                    x3_battleRosterCursorSet(index, 0);
                    break;
                }
            }
        }
    }
}

/* Puts the cursor of a roster on entry index when index is below BATTLE_ROSTER_CURSOR_ENTRY_COUNT; for roster 0 the
   entry id battleRosterEntryIdGet gives there must also be below BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT. Returns 1 when
   the cursor was set, 0 when it was left alone. */
s32 x3_battleRosterCursorSet(s32 index, s32 rosterIndex) {
    s32 entryId;
    if (index < BATTLE_ROSTER_CURSOR_ENTRY_COUNT) {
        if (rosterIndex == 0) {
            entryId = x3_battleRosterEntryIdGet(index, rosterIndex);
            if (entryId >= BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT) {
                return 0;
            }
        }
        x3_gBattleRosterTable.rosterPair.rosters[rosterIndex].cursor = index;
        return 1;
    }
    return 0;
}

/* Moves the cursor of the current roster forward to the next entry battleRosterCursorSet accepts, wrapping over the
   first one to three entries. Returns 1 when the cursor moved. */
s32 x3_battleCurrentRosterCursorAdvance(void) {
    s32 step;
    s32 rosterIndex;
    s32 cursor;
    s32 count;
    s32 wrapCount;
    rosterIndex = x3_battleCurrentRosterIndexGet();
    cursor = x3_battleRosterGet(rosterIndex)->cursor;
    count = x3_battleRosterEntryIdCountGet(rosterIndex);
    wrapCount = count;
    if (count > BATTLE_ROSTER_CURSOR_ENTRY_COUNT) {
        wrapCount = BATTLE_ROSTER_CURSOR_ENTRY_COUNT;
    } else if (count <= 0) {
        wrapCount = 1;
    }
    for (step = 1; step < wrapCount; step++) {
        if (x3_battleRosterCursorSet((cursor + step) % wrapCount, rosterIndex)) {
            break;
        }
    }
    return cursor != x3_battleRosterGet(rosterIndex)->cursor;
}

/* Returns the index of entryId in its roster (roster 1 from BATTLE_ROSTER1_FIRST_ENTRY_ID on, else roster 0), or -1
   when the roster does not hold it. */
s32 x3_battleRosterEntryIdIndexGet(s32 entryId) {
    BattleRoster *roster;
    s32 index;
    s32 result;
    roster = x3_battleRosterGet(entryId >= BATTLE_ROSTER1_FIRST_ENTRY_ID);
    result = -1;
    for (index = 0; index < roster->entryIdCount; index++) {
        if (roster->entryIds[index] == entryId) {
            result = index;
            break;
        }
    }
    return result;
}

/* For each of the three entry ids (zero is skipped): finds it in its roster, adding it first when it is missing, then
   swaps it into position handleOrdinal of that roster. */
void x3_battleUpdateEntryKinds(s32 firstEntryId, s32 secondEntryId, s32 thirdEntryId) {
    s32 entryIds[3];
    s32 entryId;
    s32 handleOrdinal;
    s32 resolvedEntryIndex;
    s32 retriedEntryIndex;

    entryIds[0] = firstEntryId;
    entryIds[1] = secondEntryId;
    entryIds[2] = thirdEntryId;
    for (handleOrdinal = 0; handleOrdinal < 3; handleOrdinal++) {
        entryId = entryIds[handleOrdinal];
        if (entryId != 0) {
            resolvedEntryIndex = x3_battleRosterEntryIdIndexGet(entryId);
            if (resolvedEntryIndex == -1) {
                x3_battleRosterEntryIdAdd(entryIds[handleOrdinal]);
                retriedEntryIndex = x3_battleRosterEntryIdIndexGet(entryIds[handleOrdinal]);
                resolvedEntryIndex = retriedEntryIndex;
            }
            x3_battleRosterEntrySwap(handleOrdinal, resolvedEntryIndex,
                                  entryIds[handleOrdinal] >= BATTLE_ROSTER1_FIRST_ENTRY_ID);
        }
    }
}

/* Index (0 or 1) of the current roster. */
s32 x3_battleCurrentRosterIndexGet(void) {
    return x3_gBattleRosterTable.currentRosterIndex;
}

/* Returns 1 when bit bitIndex is set in the roster table's entry mask, else 0. */
s32 x3_testFlagBit(s32 bitIndex) {
    int mask;
    mask = 1 << (bitIndex & 31);
    return (x3_gBattleRosterTable.entryMask & mask) != 0;
}

/* Stores the two guest entry ids (VM native ptSetGuest); a lone second guest moves to the first place. */
void x3_battleRosterHeaderPairSet(s32 firstGuestEntryId, s32 secondGuestEntryId) {
    s32 firstGuest;
    s32 secondGuest;
    firstGuest = firstGuestEntryId;
    secondGuest = secondGuestEntryId;
    if ((firstGuest == 0) && (secondGuest != 0)) {
        firstGuest = secondGuest;
        secondGuest = 0;
    }
    x3_gBattleRosterTable.firstGuestEntryId = firstGuest;
    x3_gBattleRosterTable.secondGuestEntryId = secondGuest;
}

/* For a roster 1 entry id (0xD..0x10), returns its linked roster 0 entry id number index & 1, counting only the
   linked ids present in roster 0 (present ones first); 0 when there is none or for any other entry id. */
s32 x3_battleRosterLinkedEntryIdGet(s32 entryId, s32 index) {
    static const u8 gBattleRosterLinkedEntryIds[4][2] = {{7, 6}, {3, 4}, {5, 1}, {2, 0}};
    s32 linked[2];
    s32 linkedEntryId;
    memset(linked, 0, sizeof(linked));
    linkedEntryId = 0;
    if (entryId >= BATTLE_ROSTER1_FIRST_ENTRY_ID && entryId <= BATTLE_ROSTER1_LAST_ENTRY_ID) {
        linked[0] = gBattleRosterLinkedEntryIds[entryId - BATTLE_ROSTER1_FIRST_ENTRY_ID][0];
        linked[1] = gBattleRosterLinkedEntryIds[entryId - BATTLE_ROSTER1_FIRST_ENTRY_ID][1];
        if (x3_battleRosterHasEntryId(linked[1]) == 0) {
            linked[1] = 0;
        }
        if (x3_battleRosterHasEntryId(linked[0]) == 0) {
            linked[0] = linked[1];
            linked[1] = 0;
        }
        linkedEntryId = linked[index & 1];
    }
    return linkedEntryId;
}

/* .data: the roster table, zero until newGameStateReset fills it. */
BattleRosterTable x3_gBattleRosterTable = {0};

/* .sdata: the save abort flag and two words after it that nothing reads. */
s32 x3_gSaveAbortTrailingWordA = 0;
s32 x3_gSaveAbortTrailingWordB = 0;
