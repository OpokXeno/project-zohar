/* header_harvest: hand-maintained (owner header of the main menu; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_MAINMENU_H
#define INCLUDE_MAIN_MAINMENU_H

/* Functions of mainMenu.c used by other TUs. */

#include "shared.h"
#include "main/pagedTable.h"

/* Swaps the target levels of the two stepped values when the swap state (shouldSwap > 0) changes. */
void x3_sceneSetSwapTargets(s32 shouldSwap);
/* Gives activeStepTarget to the stepped value of the roster shown and 0 to the other one. */
void x3_sceneSetStepTargets(s32 activeStepTarget);
/* Makes recordToActivate the table that takes the pad (flag 0x8, wave phase 0); the previous one loses the flag. */
void x3_sceneSetActiveRecord(PagedTable *recordToActivate);
/* Mirrors setupFlags bits 0x8/0x10 into controlBits and forwards to keyGuideSetStandard. */
void x3_sceneKeyGuideSetup(s32 setupFlags, const char *buttonText);
/* Clears pendingMode and copies requestedMode to activeMode. */
void x3_sceneCommitMode(void);
/* Moves the roster table cursor past the roster ids 8..12 and stores the id it stops on. */
void x3_sceneRosterCursorSkipReserved(s32 stepBackward);
/* Marks the roster table entries of roster ids 8..12 (key flag 0x100) and sets controlBits 0x20. */
void x3_sceneLockRosterEntries(void);
/* Clears key flag 0x100 of every roster table entry and controlBits 0x20. */
void x3_sceneUnlockRosterEntries(void);
/* Clears gMainMenu, the buffer cursor and the payload sections, and resets the memory-card options. */
void x3_sceneReset(void);
/* Draws bodyText under titleText (both messageTextGet results) on a plain box at (0x100, 0xA0). */
void x3_sceneShowMessagePair(const char *bodyText, const char *titleText);
/* sceneShowMessagePair with the fixed message pairs their names give (body text; title 0x5A, 0xE4 or 0xE9). */
void x3_sceneShowMsgPair139(void);
void x3_sceneShowMsgPair1D1(void);
void x3_sceneShowMsgPairD7(void);
void x3_sceneShowMsgPairE5(void);
void x3_sceneShowMsgPairE7(void);
void x3_sceneShowMsgPairE8(void);
void x3_sceneShowMsgPair166(void);
void x3_sceneShowMsgPair167(void);

/* Types and functions owned by mainMenu.c: MainMenu, the 0x10E0-byte menu block at gMainMenu, and
   MainMenuPage, its 0xB0-byte page record. */

#include "main/battle_stats.h"
#include "main/padStatus.h"
#include "main/shardField.h"
#include "main/cameraActor.h"
#include "main/sheetFrame.h"
#include "main/partyRoster.h"

/* Number of pages (MainMenu.pages, MainMenu.pageDraw). */
#define MAIN_MENU_PAGE_COUNT 11

/* Page numbers (MainMenu.currentPage). Main list entry n opens page n + 1. Pages 7 and 8 have no list: they run
   the Segment File and Database screens before the menu exits or returns to page 0. */
#define MAIN_MENU_PAGE_MAIN 0         /* +0x0F0: the main list */
#define MAIN_MENU_PAGE_ITEM 1         /* +0x1A0: category 0 items (itemCharacterUse, inventoryCountAdd) */
#define MAIN_MENU_PAGE_ETHER 2        /* +0x250: a caster's ethers and their target (etherHealUse) */
#define MAIN_MENU_PAGE_SKILL_BOARD 3  /* +0x300: skillBoardCameraAttach, skillBoardRow* */
#define MAIN_MENU_PAGE_EQUIP 4        /* +0x3B0: equipMenuTableFill, equipSlotGet, savedStats */
#define MAIN_MENU_PAGE_STATUS 5       /* +0x460: the lists of the selected roster entry (statusPage*) */
#define MAIN_MENU_PAGE_ROSTER_ORDER 6 /* +0x510: battleRosterEntrySwap, battleRosterCursorSet */
#define MAIN_MENU_PAGE_SEGMENT_FILE                                                                                    \
    7 /* +0x5C0: Segment File screen; no list; runs segmentFileInit and waits for segmentFileDone */
#define MAIN_MENU_PAGE_DATABASE                                                                                        \
    8 /* +0x670: Database screen; no list; runs databaseScreenInit and waits for databaseExitRequested */
#define MAIN_MENU_PAGE_OPTIONS                                                                                         \
    9 /* +0x720: the options page: vibration, stream-mode and save-image settings (optionsPageDraw draws it) */
#define MAIN_MENU_PAGE_PROMPT 10 /* +0x7D0: no page functions; opening it starts the Yes/No prompt */

/* MainMenu.controlBits: the menu-wide control bits (pad, roster cards, exit). */
#define MAIN_MENU_CONTROL_ROSTER_KEYS 0x1   /* pad 0x4/0x8 move the cursor of rosterTable[swapTargets] */
#define MAIN_MENU_CONTROL_MAIN_KEYS 0x2     /* pad 0x1/0x2 step the main list and switch the page */
#define MAIN_MENU_CONTROL_NO_EXIT 0x4       /* pad 0x10 does not close the menu */
#define MAIN_MENU_CONTROL_ROSTER_MARKS 0x8  /* set by the item pages, cleared by page 6: roster bars draw with flags 3 \
                                             */
#define MAIN_MENU_CONTROL_ROSTER_MOVED 0x10 /* cleared every frame, set when the roster cursor moved */
#define MAIN_MENU_CONTROL_ROSTER_LOCKED 0x20 /* sceneLockRosterEntries: roster ids 8..12 are skipped */
#define MAIN_MENU_CONTROL_PROMPT_OPEN 0x40   /* set while page 10 is current, cleared by every other page */
#define MAIN_MENU_CONTROL_AUTOPLAY 0x100     /* startOptions bit 0x2: autoplayTick runs */
#define MAIN_MENU_CONTROL_SYNOPSIS 0x200 /* set at init when the pool has room: PAD_L2 / PAD_R2 opens synopsisViewer   \
                                          */
#define MAIN_MENU_CONTROL_ROSTER_ORDER_RETURN 0x400 /* page 6: cancel on the roster returns to step 1, not page 0 */
/* Bit 0x80 is read and written too; its role is not settled. */

/* One list of a page, 0x44 bytes: the table, the fade level and the mode byte its drawing uses. */
typedef struct MainMenuPageList {
    PagedTable table;  /* +0x00 */
    SteppedValue fade; /* +0x3C: alpha of table, level / 0x80 of the page alpha; for lists[1] also of the sheet */
    u8 mode;           /* +0x40: 0 = table is not animated or drawn; 1, 2 (3 for the detail list) pick the
                          form the draw callback draws */
} MainMenuPageList;

/* One page of the menu, 0xB0 bytes: a short list and a long (detail) list, the frame sheet of the detail list, the
   step of the page's own state machine and the two alpha values of the page. */
typedef struct MainMenuPage {
    /* [0] the list of the page, [1] the second, long list (equipMenuTableFill fills the equip page's).
       An array, not two named lists: saveLoadMenuSwitchPage addresses the detail fade through lists[1]. */
    MainMenuPageList lists[2]; /* +0x00 */
    TiFrameSheet sheet;        /* +0x88: frame sheet of lists[1] */
    u32 step : 4;              /* +0xA8 bits 0..3: step of the page, the argument of its enter function */
    u32 previousStep : 4;      /* +0xA8 bits 4..7: the step before it */
    u32 selectedEntry : 4;     /* +0xA8 bits 8..11: pages 4 and 5; page 5 restores it from page5Cursor */
    u32 roster : 1;            /* +0xA8 bit 12: the roster the page works on (0 or 1, index of rosterTable) */
    u32 choice : 3;            /* +0xA8 bits 13..15: pages 3, 4 and 5; page 4 shows message 0x383 + choice */
    s16 drawAlpha;             /* +0xAA: 0..0x80, raised while the page is current; the draw callback gets it */
    SteppedValue alpha;        /* +0xAC: the table is drawn at (0x80 - alpha.level) / 0x80 of the page alpha */
} MainMenuPage;

/* Draw callback of a page: rawAlpha is the page's drawAlpha (the callbacks mask it with 0xFF). */
typedef void (*MainMenuPageDraw)(s32 rawAlpha);
/* Update callback of the current page: status is what pagedTableUpdate stored for the active table (entry + 1 when
   one was chosen, negative on cancel, 0 otherwise) and statusBits is its return value. Every page's update has
   both parameters, also the two that read neither (segmentFilePageUpdate, databasePageUpdate). */
typedef void (*MainMenuPageUpdate)(s32 status, s32 statusBits);
/* Draws the message window shown over the pages (one of the sceneShowMsgPair* functions). */
typedef void (*MainMenuMessageDraw)(void);

/* The menu block at gMainMenu: 0x10E0 bytes, allocated and cleared by mainMenuAllocate. */
typedef struct MainMenu {
    PagedTable *activeRecord;                 /* 0x0000: the table that takes the pad (sceneSetActiveRecord) */
    BattleStats savedStats;                   /* 0x0004: stats of the character before the previewed change */
    u16 openingTick;                          /* 0x00EC: frames since the menu opened, stops at 0xFF */
    u8 currentPage;                           /* 0x00EE: index of pages and pageDraw */
    u8 previousPage;                          /* 0x00EF: the page that was current before */
    MainMenuPage pages[MAIN_MENU_PAGE_COUNT]; /* 0x00F0 */
    PagedTable rosterTable[2];                /* 0x0880: the entries of roster 0 and roster 1 */
    PagedTable rosterPickTable[2];            /* 0x08F8: second cursor on the same entries (the one picked first) */
    PagedTable inventoryTable;                /* 0x0970: keys (category << 8) | item */
    SteppedValue inventoryFade;               /* 0x09AC: alpha of inventoryTable and inventorySheet */
    TiFrameSheet inventorySheet;              /* 0x09B0: frame sheet of inventoryTable */
    s16 inventoryBuiltKind;                   /* 0x09D0: list kind + 1 of the last build of inventoryTable */
    s16 applicableEntryCount;                 /* 0x09D2: roster entries the current item applies to */
    MainMenuPageDraw pageDraw[MAIN_MENU_PAGE_COUNT]; /* 0x09D4: by page; null for page 10 */
    MainMenuPageUpdate pageUpdate;                   /* 0x0A00: update of the current page, called every frame */
    MainMenuMessageDraw messageDraw;                 /* 0x0A04: null when no message window is shown */
    u8 requestedMode;                                /* 0x0A08: startOptions bit 0x1: the roster the menu opened on */
    u8 swapTargets;                                  /* 0x0A09: the roster shown (index of rosterTable) */
    SteppedValue primaryStep;                        /* 0x0A0A: alpha of the roster 0 bar */
    SteppedValue secondaryStep;                      /* 0x0A0E: alpha of the roster 1 bar */
    SteppedValue colorScaleStep;                     /* 0x0A12: xglFontSetColorScale level of the roster bars */
    u8 unmodeled_A16[0xA20 - 0xA16];
    ShardFieldBlock backgroundBlock; /* 0x0A20: the block of shardFieldInit / shardFieldUpdate */
    CameraActor skillBoardView;      /* 0x0D60: skill-board camera; its character (0x0DA0) is the roster
                                     id sceneRosterCursorSkipReserved stores */
    ChoicePrompt prompt;             /* 0x0DC0: Yes/No prompt (choicePromptInit / Update / Draw) */
    u8 collectedIds[0xFCC - 0xDCC];  /* 0x0DCC: id list of inventoryHeldItemsCollect,
                                        characterSlotValuesCollect and equipMenuTableFill */
    char sheetText[0x10CC - 0xFCC];  /* 0x0FCC: the text sheetShowFormattedMessage formats and shows as the sheet */
    u16 autoplayTick;                /* 0x10CC: frames of the MAIN_MENU_CONTROL_AUTOPLAY run */
    u16 controlBits;                 /* 0x10CE: MAIN_MENU_CONTROL_* */
    u8 itemPageOpened;               /* 0x10D0: set on the first entry of the item list from step 1 */
    u8 etherCursor;                  /* 0x10D1: cursor the ether list returns to */
    u8 equipCursor[2];               /* 0x10D2: by roster, cursor pages[4].lists[0].table returns to */
    u8 page5Cursor[2];               /* 0x10D4: by roster, selectedEntry pages[5] returns to at step 3 */
    u8 pendingMode;                  /* 0x10D6: cleared by every page's enter function */
    u8 activeMode;                   /* 0x10D7: the roster bit the current page keeps (sceneCommitMode) */
    u8 gatedMainEntry;               /* 0x10D8: main list entry kept disabled until skillBgIsReady */
    u8 equipPairOpen;                /* 0x10D9: equipPairSlotOpen result stored by equipPairSlotOpenStore */
    u8 startPending;                 /* 0x10DA: nonzero ends the frame loop (1 closed, 2 aborted) */
    u8 unmodeled_10DB[0x10E0 - 0x10DB];
} MainMenu;

/* Bits 0x1 and 0x2 are read after the menu closed; mainMenuScreenOpen clears it. */
extern s8 x3_gMainMenuExitActions;
/* PORT: nonzero when the player chose the main menu's Save row (saves.save_anywhere) and the field should open the
 * save screen once the menu cross-fade finishes. */
extern int x3_gMainMenuSaveChosen;

/* Swaps the target levels of the two stepped values when the swap state (shouldSwap > 0) changes. */
/* 0x00225BD8 */ void x3_sceneSetSwapTargets(s32 shouldSwap);
/* Gives activeStepTarget to the stepped value of the roster shown and 0 to the other one. */
/* 0x00225C08 */ void x3_sceneSetStepTargets(s32 activeStepTarget);
/* Makes recordToActivate the table that takes the pad (flag 0x8, wave phase 0); the previous one loses the flag. */
/* 0x00225C80 */ void x3_sceneSetActiveRecord(PagedTable *recordToActivate);
/* Mirrors setupFlags bits 0x8/0x10 into voiceControlBits and forwards to keyGuideSetStandard. */
/* 0x00225CC0 */ void x3_sceneKeyGuideSetup(s32 setupFlags, const char *buttonText);
/* Clears pendingMode and copies requestedMode to activeMode. */
/* 0x00225D20 */ void x3_sceneCommitMode(void);
/* Moves the roster table cursor past the roster ids 8..12 and stores the id it stops on. */
/* 0x00225D38 */ void x3_sceneRosterCursorSkipReserved(s32 stepBackward);
/* Marks the roster table entries of roster ids 8..12 (PAGED_TABLE_KEY_DISABLED) and sets
   SAVE_LOAD_CONTROL_ROSTER_LOCKED. */
/* 0x00225DB8 */ void x3_sceneLockRosterEntries(void);
/* Clears PAGED_TABLE_KEY_DISABLED of every roster table entry and SAVE_LOAD_CONTROL_ROSTER_LOCKED. */
/* 0x00225E50 */ void x3_sceneUnlockRosterEntries(void);
/* Clears gMainMenu, the buffer cursor and the payload sections, and resets the memory-card options. */
/* 0x00225EB0 */ void x3_sceneReset(void);
/* Draws bodyText under titleText (both messageTextGet results) on a plain box at (0x100, 0xA0). */
/* 0x00225ED8 */ void x3_sceneShowMessagePair(const char *bodyText, const char *titleText);
/* sceneShowMessagePair with the fixed message pairs their names give (body text; title 0x5A, 0xE4 or 0xE9). */
/* 0x00225F40 */ void x3_sceneShowMsgPair139(void);
/* 0x00225F78 */ void x3_sceneShowMsgPair1D1(void);
/* 0x00225FB0 */ void x3_sceneShowMsgPairD7(void);
/* 0x00225FE8 */ void x3_sceneShowMsgPairE5(void);
/* 0x00226020 */ void x3_sceneShowMsgPairE7(void);
/* 0x00226058 */ void x3_sceneShowMsgPairE8(void);
/* 0x00226090 */ void x3_sceneShowMsgPair166(void);
/* 0x002260C8 */ void x3_sceneShowMsgPair167(void);
/* 0x00226100 */ s32 x3_mainMenuAllocate(s32 startOptions);
/* builds every table, sets the callbacks and opens page 0 */
/* 0x00226190 */ void x3_mainMenuInit(s32 startOptions);
/* stores the three cursors in gSaveGameHeader and frees the block */
/* 0x00226958 */ void x3_mainMenuFree(void);
/* CompletionCallback: draws the frame (pages, roster bars, prompt, help) */
/* 0x002269F8 */ void x3_mainMenuDraw(void);
/* makes page current and enters it */
/* 0x00226F18 */ void x3_mainMenuSetPage(s32 page);
/* leaves the current page for page (main list stepped) */
/* 0x00227450 */ void x3_saveLoadMenuSwitchPage(s32 page);
/* Update callback of page 0 */
/* 0x002277E0 */ void x3_mainPageUpdate(s32 status, s32 statusBits);
/* Draw callback of page 0 */
/* 0x00227A38 */ void x3_mainPageDraw(s32 rawAlpha);
/* equipMenuTableFill for the selected roster entry and slot */
/* 0x00227B60 */ void x3_equipPageFillDetail(void);
/* 0x00227BD8 */ void x3_sheetShowFormattedMessage(char *sheetText, s32 messageOffset);
/* fills table with (category << 8) | item keys */
/* 0x00227C40 */ void x3_inventoryTableBuild(PagedTable *table, s32 recentOnly, s32 roster);
/* marks the roster entries the table's current item applies to; null clears the marks */
/* 0x00227E60 */ void x3_rosterEntriesMarkApplicable(PagedTable *table);
/* 1 when any entry of either roster can equip the item */
/* 0x00228058 */ s32 x3_rosterAnyCanEquip(s32 category, s32 itemId);
/* opens the equip page on the item (category << 8) | item */
/* 0x00228110 */ void x3_equipPageSelectItem(u32 itemKey);
/* 0x00228248 */ void x3_equipPairSlotOpenStore(u8 *statusOut, s32 statusIndex);
/* 1 when enabled is nonzero and L2, R2, L1, R1 or TRIANGLE is pressed on pad 0. Parameter is s32, not u8: the asm
   never masks it on entry, which a u8 parameter would. */
/* 0x002282A0 */ s32 x3_padButtonPressedIf(s32 enabled);
/* Update callback of page 4 */
/* 0x002282C8 */ void x3_equipPageUpdate(s32 status, s32 statusBits);
/* enters step 1..12 of page 4 */
/* 0x00228E18 */ void x3_equipPageSetStep(s32 step);
/* draws an equip page */
/* 0x00229828 */ void x3_equipPageDrawPanel(u8 rawAlpha, MainMenuPage *page, PagedTable *rosterTable,
                                         BattleStats *savedStats);
/* Draw callback of page 4 */
/* 0x0022A490 */ void x3_equipPageDraw(s32 rawAlpha);
/* 1 when page 5's selection can be confirmed (list kind of selectedEntry, choice 0) */
/* 0x0022A810 */ s32 x3_statusPageCanConfirm(void);
/* 1 when one of the learn groups 1..0x3C gives character 1..12 the entry (kind, id) */
/* 0x0022A888 */ s32 x3_learnGroupHasEntry(s32 character, s32 kind, s32 id);
/* fills pages[5].lists[1].table for a gStatusPageListKinds kind */
/* 0x0022A928 */ void x3_statusPageListBuild(s32 listKind);
/* Update callback of page 5 */
/* 0x0022AE58 */ void x3_statusPageUpdate(s32 status, s32 statusBits);
/* enters a step of page 5 */
/* 0x0022B3A0 */ void x3_statusPageSetStep(s32 step);
/* Draw callback of page 5 */
/* 0x0022B768 */ void x3_statusPageDraw(s32 rawAlpha);
/* Update callback of page 6 */
/* 0x0022C130 */ void x3_rosterOrderPageUpdate(s32 status, s32 statusBits);
/* enters a step of page 6 */
/* 0x0022C438 */ void x3_rosterOrderPageSetStep(s32 step);
/* Draw callback of page 6 */
/* 0x0022C878 */ void x3_rosterOrderPageDraw(s32 rawAlpha);
/* fills pages[1].lists[1].table from collectedIds */
/* 0x0022C938 */ void x3_itemPageListBuild(void);
/* Update callback of page 1 */
/* 0x0022CBC0 */ void x3_itemPageUpdate(s32 status, s32 statusBits);
/* enters a step of page 1 */
/* 0x0022D1C8 */ void x3_itemPageSetStep(s32 step);
/* Draw callback of page 1 */
/* 0x0022D540 */ void x3_itemPageDraw(s32 rawAlpha);
/* fills pages[2].lists[0].table from characterSlotValuesCollect */
/* 0x0022D970 */ void x3_etherPageListBuild(void);
/* Update callback of page 2 */
/* 0x0022DAF8 */ void x3_etherPageUpdate(s32 status, s32 statusBits);
/* enters a step of page 2 */
/* 0x0022DF20 */ void x3_etherPageSetStep(s32 step);
/* Draw callback of page 2 */
/* 0x0022E320 */ void x3_etherPageDraw(s32 rawAlpha);
/* fills pages[3].lists[1].table for cameraActor's page and row */
/* 0x0022E5D8 */ void x3_skillBoardPageListBuild(void);
/* Update callback of page 3 */
/* 0x0022E740 */ void x3_skillBoardPageUpdate(s32 status, s32 statusBits);
/* enters a step of page 3 */
/* 0x0022EF20 */ void x3_skillBoardPageSetStep(s32 step);
/* Draw callback of page 3 */
/* 0x0022F498 */ void x3_skillBoardPageDraw(s32 rawAlpha);
/* Update callback of page 9 (vibration, stream mode) */
/* PORT: one update of the entry of the game's options under the cursor, shared with the options the title opens. */
void x3_optionsEntryStep(s32 entry);
/* 0x0022F910 */ void x3_optionsPageUpdate(s32 status, s32 statusBits);
/* 0x0022FBF8 */ void x3_optionsPageDraw(s32 rawAlpha);
/* 0x0022FC60 */ void x3_segmentFilePageUpdate(s32 status, s32 statusBits);
/* 0x0022FCF0 */ void x3_segmentFilePageDraw(s32 rawAlpha);
/* 0x0022FD18 */ void x3_databasePageUpdate(s32 status, s32 statusBits);
/* 0x0022FDC0 */ void x3_databasePageDraw(s32 rawAlpha);
/* one frame of input, page update and fades */
/* 0x0022FE10 */ void x3_mainMenuScreenUpdate(void);
/* VM entry: pool, mainMenuScreenOpen, gMainMenuExitActions follow-up */
/* 0x00230218 */ s32 x3_mainMenuRun(s32 startOptions);
/* 0x002302B0 */ s32 x3_mainMenuScreenOpen(s32 requested);
/* frame loop until startPending; returns 0 */
/* 0x00230348 */ s32 x3_mainMenuLoop(s32 startOptions);

#endif /* INCLUDE_MAIN_MAINMENU_H */
