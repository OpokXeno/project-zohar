#include "common.h"
#include "main/partyRoster.h"
#include "main/sheetFrame.h"
#include "main/padStatus.h"
#include "main/fontQueue.h"
#include "main/menuStatusWindows.h"
#include "main/equipSkill.h"
#include "ov02/battle_unit_slots.h"
#include "ov02/calc.h"
#include "main/pagedTable.h"
#include "ov02/battle_data_records.h"
#include "main/gameLoopRuntime.h"
#include "main/runtime.h"
#include "main/helpLine.h"
#include "main/mainMenu.h"
#include "main/keyGuide.h"
#include "main/systemMessageTable.h"
#include "main/xglFontDraw.h"
#include "main/portraitCell.h"

void x3_fontDrawRotatedSpriteU232(ScreenPoint *pos, s32 cornerIndex, s32 offsetX, s32 offsetY);

/* Menu functions this screen calls with records of its own view of their arguments. */

/* The PagedTable entries of this screen hold ids (message ids, item ids, character ids and kinds), not pointers:
   they are stored with (void *) and read back with (s32). */

/* The shop table read from mnu\shop\NN.shp into gShopTable (0x214 bytes). */
typedef struct ShopTable {
    u8 entries[0x200]; /* +0x000: the item ids of every list */
    u8 counts[8];      /* +0x200: item count of each list (by bit row) */
    u8 offsets[8];     /* +0x208: first entry of each list */
    u8 tailA;
    u8 tailB;
    u16 tailC;
} ShopTable;

u8 x3_gShopTableResetFlag = 0;

u8 x3_gShopEquipChanged = 0;

/* Clears a ShopTable's counts, offsets and tail bytes and gShopTableResetFlag. The loop runs nine times, so index 8
   also clears offsets[0] (from counts) and hasCharacterEquipment (from offsets). */
void x3_shopTableClear(ShopTable *cellBlock) {
    s32 cellIndex;

    for (cellIndex = 0; cellIndex < 9; cellIndex++) {
        cellBlock->counts[cellIndex] = 0;
        cellBlock->offsets[cellIndex] = 0;
    }
    cellBlock->tailA = 0;
    cellBlock->tailC = 0;
    cellBlock->tailB = 0;
    x3_gShopTableResetFlag = 0;
}

typedef struct ShopItemFrame {
    const char *title; /* 0x00: messageTextGet(84) */
    u8 unk04[0x8];
    u8 unk0C;
    u8 unk0D;
    u8 unk0E;
    u8 unk0F;
    u16 unk10;
    u16 unk12;
    u16 unk14;
    u16 unk16;
    u8 unk18[0x8];
    SteppedValue fadeMenu;  /* 0x20 */
    SteppedValue fadePanel; /* 0x24 */
    SteppedValue fadeCards; /* 0x28 */
    ChoicePrompt prompt;
} ShopItemFrame;

typedef union BitRows {
    u64 words[27];
    u8 rows[9][24];
} BitRows;

/* The shop state at gShopState (0x9D0 bytes). */
typedef struct ShopState {
    ShardFieldBlock shardBlock; /* +0x000: the shard field (shardFieldInit, shardFieldUpdate) */
    PagedTable commandMenu;     /* +0x340: the top menu, entries are message ids (100..107, 118) */
    PagedTable slotKinds;       /* +0x37C */
    PagedTable itemList;        /* +0x3B8 */
    PagedTable partyList;       /* +0x3F4: entries are character ids */
    ShopItemFrame itemFrame;    /* +0x430 */
    BattleStats savedStats;     /* +0x468: the stats equipPageDrawPanel compares against */
    MainMenuPage equipPage;     /* +0x550: the equip panel's page (equipPageDrawPanel) */
    u8 unmodeled_600[0x664 - 0x600];
    MainMenuMessageDraw messageDraw; /* +0x664 */
    u8 collectedIds[0x100];          /* +0x668 */
    char cdPath[0x80];               /* +0x768 */
    char sheetText[0x100];           /* +0x7E8 */
    BitRows bitRows;                 /* +0x8E8 */
    u8 scene;                        /* +0x9C0 */
    u8 subState;
    s8 shopMode;    /* +0x9C2 */
    u8 category;    /* +0x9C3 */
    u8 detailState; /* +0x9C4 */
    u8 matchCount;  /* +0x9C5 */
    u8 unk9C6[2];
    u16 screenFade;
    u8 pairSlotOpen; /* +0x9CA */
    u8 unmodeled_9CB[0x9D0 - 0x9CB];
} ShopState;

static ShopState *gShopState;

/* Returns the item data of the current entry of the item list: the lookup by slot kind when the slot kinds list is
 * filled and shopMode bit 2 is set, else the battle slot of that entry; 0 when the item list is empty. */
ItemData *x3_shopCurrentItemData(void) {
    s32 resolvedCategory;
    s32 currentItemId;
    ItemData *itemData;
    ItemData *keyedItemData;
    s32 slotKindEntry;
    s32 itemId;

    itemData = 0;
    if (gShopState->itemList.filledEntryCount != 0) {
        currentItemId = (s32)x3_pagedTableGetCurrentEntry(&gShopState->itemList);
        if ((gShopState->slotKinds.filledEntryCount != 0) && (gShopState->shopMode & 2)) {
            slotKindEntry = (s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds);
            resolvedCategory = x3_slotKindResolve(slotKindEntry);
            itemId = (s32)x3_pagedTableGetCurrentEntry(&gShopState->itemList);
            keyedItemData = x3_itemDataGet(resolvedCategory, itemId);
        } else {
            /* The original calls battleItemRecordGet itself (itemDataGet(0, ...) adds a call); its CombatCommand is
               ItemData's category 0 member. */
            keyedItemData = (ItemData *)x3_battleItemRecordGet(currentItemId);
        }
        itemData = keyedItemData;
    }
    return itemData;
}

/* Moves the partyList cursor one entry per step until it stands on one of the five entries 8..12; returns
   whether it does. */
s32 x3_shopPartyCursorSeek(s32 stepBackward) {
    s32 relativeKind;

    relativeKind = (s32)x3_pagedTableGetCurrentEntry(&gShopState->partyList) - 8;
    while (relativeKind >= 0 && relativeKind < 5) {
        if (stepBackward != 0) {
            x3_pagedTableMoveCursor(&gShopState->partyList, -1);
        } else {
            x3_pagedTableMoveCursor(&gShopState->partyList, 1);
        }
        relativeKind = (s32)x3_pagedTableGetCurrentEntry(&gShopState->partyList) - 8;
    }
    return relativeKind >= 0 && relativeKind < 5;
}

/* Sets flag 0x100 on every partyList entry whose kind is one of 8..12. */
void x3_shopPartyMarkEntries(void) {
    s32 entryIndex;
    s32 entryCount;
    s32 relativeKind;

    entryCount = gShopState->partyList.filledEntryCount;
    for (entryIndex = 0; entryIndex < entryCount; entryIndex++) {
        relativeKind = (s32)x3_pagedTableGetEntryAt(&gShopState->partyList, entryIndex) - 8;
        if (relativeKind >= 0 && relativeKind < 5) {
            PagedTable *kindTable = &gShopState->partyList;

            if (kindTable->capacity != 0) {
                kindTable->entryKeys[entryIndex].flags |= 0x100;
            }
        }
    }
}

/* Returns 1 when the "seen" bit of item `bit` in the bit row of category `category` of gShopState is clear (the item is
 * new). */
s32 x3_shopItemIsNew(s32 category, s32 bit) {
    s32 byteIndex;

    byteIndex = bit >> 3;
    bit = 1 << (bit & 7);
    return !(gShopState->bitRows.rows[category][byteIndex] & bit);
}

extern BitRows x3_gShopSeenItems;

/* Marks item `bit` of category `category` as seen in the template bit rows gShopSeenItems. */
void x3_shopItemMarkSeen(s32 category, s32 bit) {
    s32 byteIndex;

    byteIndex = bit >> 3;
    bit = 1 << (bit & 7);
    x3_gShopSeenItems.rows[category][byteIndex] |= bit;
}

/* Item count limit: 10 for item 56 of category 0, otherwise 99. Used as the maximum count of an item in the shop lists.
 */
static s32 shopItemCountLimit(s32 flag, s32 key) {
    if (flag == 0 && key == 56) {
        return 10;
    }
    return 99;
}

void *x3_memPoolAlloc(s32 size);

int x3_inventoryMoneyAdd(int amount);

void x3_menuDrawListInit(void);

void x3_systemMessageTableEnable(void);

s32 x3_xglCdReadFile(void *dst, void *aux, s32 a, s32 b);

s32 x3_xglCdServiceIfPending();

void x3_filterGlobalFadeInStart(void *command);

void x3_filterGlobalFadeAwayStart(void *command);

void x3_slotSetupMode0(s32 x, s32 y, void *slot);

u8 *x3_stateBlockGet(void);

void x3_pxySetColorScale(void *scale);

void x3_pxyEnableFlag8(void);

void x3_messageSystemStep(void);

void x3_XenoActorDisp(void);

void x3_menuFrameStep(void);

void x3_shopSceneEnter(s32 scene);

void x3_xglPadSetRepeat(s32 port, s32 mask, s32 delay, s32 interval);

typedef struct CdPath {
    char text[18];
} CdPath;

typedef struct CdCommand {
    u8 head[16];
    s32 tail;
} CdCommand;

typedef struct GameLoopRuntime {
    s32 flags;
    u8 unk004[0x170];
    u8 unk174[4];
} GameLoopRuntime;

static ShopTable *gShopTable;

extern const CdPath x3_gShopFilePathFormat;

extern const CdCommand x3_gShopFadeCommand;

extern GameLoopRuntime x3_gGameLoopRuntimeStorage;

/* Sets flag 0x200 on the key of entry index when the table has a capacity. */
static inline void tableMarkKeyGap(PagedTable *table, s32 index) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags |= 0x200;
    }
}

/* Sets the top menu flags: 0x48 in the table flags and 0x100 in altPageSize. */
static inline void menuTableSetFlags(PagedTable *table) {
    table->flags |= 0x48;
    table->navOptions |= 0x100;
}


/* Allocates and fills the shop state gShopState and its 0x214-byte shop table; a shop number other than 0 first reads
 * mnu\shop\NN.shp. */
s32 x3_shopScreenInit(s32 shopNumber) {
    s32 hasDefaultEntry;
    CdPath cdFilePath;
    CdCommand cdCommand;

    x3_inventoryMoneyAdd(0);
    x3_menuDrawListInit();
    x3_pagedTablePoolInit();
    x3_systemMessageTableEnable();
    gShopState = x3_memPoolAlloc(0x9D0);
    memset(gShopState, 0, 0x9D0);
    gShopTable = x3_memPoolAlloc(0x214);
    memset(gShopTable, 0, 0x214);
    x3_shopTableClear(gShopTable);
    if (shopNumber != 0) {
        cdFilePath = x3_gShopFilePathFormat;
        sprintf(gShopState->cdPath, cdFilePath.text, shopNumber);
        x3_xglCdReadFile(gShopState->cdPath, gShopTable, 1, 0);
        cdCommand = x3_gShopFadeCommand;
        x3_filterGlobalFadeInStart(&cdCommand);
        while (x3_xglCdServiceIfPending() != 0) {
            if (x3_gGameLoopRuntimeStorage.flags & 0x40) {
                x3_slotSetupMode0(0xA0, 0x22, x3_gGameLoopRuntimeStorage.unk174);
            }
            x3_pxySetColorScale(x3_stateBlockGet() + 0x850);
            x3_pxyEnableFlag8();
            x3_messageSystemStep();
            x3_XenoActorDisp();
            x3_menuFrameStep();
        }
        x3_filterGlobalFadeAwayStart(&cdCommand);
    }
    gShopState->bitRows = x3_gShopSeenItems;
    x3_shardFieldInit(&gShopState->shardBlock);
    x3_keyGuideReset();
    x3_helpLineReset();
    x3_pagedTableInit(&gShopState->commandMenu, 10);
    x3_pagedTableSetPageSizes(&gShopState->commandMenu, 10, 0);
    hasDefaultEntry = 0;
    if (gShopTable->counts[0] != 0) {
        x3_pagedTableAppend(&gShopState->commandMenu, (void *)100, 5);
        hasDefaultEntry = 1;
    }
    if (gShopTable->tailA != 0) {
        x3_pagedTableAppend(&gShopState->commandMenu, (void *)101, 5);
        hasDefaultEntry = 0;
    }
    if (gShopTable->tailB != 0) {
        x3_pagedTableAppend(&gShopState->commandMenu, (void *)102, 5);
        hasDefaultEntry = 0;
    }
    if (gShopState->commandMenu.filledEntryCount != 0) {
        tableMarkKeyGap(&gShopState->commandMenu, gShopState->commandMenu.filledEntryCount - 1);
    }
    if (hasDefaultEntry == 0) {
        x3_pagedTableAppend(&gShopState->commandMenu, (void *)103, 5);
        x3_pagedTableAppend(&gShopState->commandMenu, (void *)104, 5);
        if (x3_battleRosterEntryIdCountGet(1) != 0) {
            x3_pagedTableAppend(&gShopState->commandMenu, (void *)105, 5);
        }
        if (gShopState->commandMenu.filledEntryCount != 0) {
            tableMarkKeyGap(&gShopState->commandMenu, gShopState->commandMenu.filledEntryCount - 1);
        }
        x3_pagedTableAppend(&gShopState->commandMenu, (void *)106, 5);
        if (x3_battleRosterEntryIdCountGet(1) != 0) {
            x3_pagedTableAppend(&gShopState->commandMenu, (void *)118, 5);
        }
    }
    x3_pagedTableAppend(&gShopState->commandMenu, (void *)107, 5);
    x3_pagedTableSetTextBox(&gShopState->commandMenu, 0, 219, 25);
    menuTableSetFlags(&gShopState->commandMenu);
    x3_pagedTableInit(&gShopState->itemList, 512);
    x3_pagedTableInit(&gShopState->partyList, 10);
    x3_pagedTableInit(&gShopState->slotKinds, 8);
    x3_helpLineSetText(x3_messageTextGet(108));
    x3_keyGuideSetStandard(7, 0);
    gShopState->screenFade = 48;
    x3_shopSceneEnter(0);
    gShopState->scene = 0;
    gShopState->shopMode = 0;
    x3_setSteppedValue(&gShopState->itemFrame.fadeMenu, 128, 128);
    x3_setSteppedValue(&gShopState->itemFrame.fadePanel, 0, 0);
    gShopState->itemFrame.unk10 = 0x70F8;
    gShopState->itemFrame.unk12 = 0x74E8;
    gShopState->itemFrame.unk14 = 0x9E0;
    gShopState->itemFrame.unk16 = 0x4F0;
    gShopState->itemFrame.unk0C = 1;
    gShopState->itemFrame.unk0D = 10;
    gShopState->itemFrame.title = x3_messageTextGet(84);
    gShopState->itemFrame.unk0E = 6;
    x3_pagedTableInit(&gShopState->equipPage.lists[0].table, 6);
    x3_pagedTableInit(&gShopState->equipPage.lists[1].table, 256);
    x3_gShopEquipChanged = 0;
    x3_xglPadSetRepeat(0, 0xF000, 300, 3);
    return 1;
}

s32 x3_xglPadSetDefaults();

s32 x3_memPoolFree(void *);

/* Closes the shop: waits for pending CD requests, ends the background field, releases the state block gShopState and
 * clears the pointer. */
void x3_shopScreenDestroy(void) {
    x3_xglPadSetDefaults();
    while (x3_xglCdServiceIfPending() != 0) {
        x3_menuFrameStep();
    }
    x3_shardFieldRelease(&gShopState->shardBlock);
    x3_memPoolFree(gShopState);
    gShopState = 0;
}

void x3_seVoiceStartDefault(unsigned int handle);

/* Equipment slot of the page: its slot menu cursor, plus 5 when ctrl bit 12 (the E.S. party) is set. */
#define equipSlotOf(page) ((page)->lists[0].table.cursor + ((page)->roster ? 5 : 0))

static inline void sheetClear(PagedTable *table) {
    table->flags &= ~PAGED_TABLE_CURSOR_UNLIT;
}

/* Sets flag 1 (the sheet's list is shown) in the sheet's list flags. */
static inline void sheetSet(PagedTable *table) {
    table->flags |= PAGED_TABLE_CURSOR_UNLIT;
}

const CdPath x3_gShopFilePathFormat = {"mnu\\shop\\%02d.shp"};

const CdCommand x3_gShopFadeCommand = {{0x0a}, 0x80};

/* Sets the mode of the equipment page (low nibble of ctrl; the old mode moves to the next nibble) and runs that mode's
 * setup. */
void x3_shopEquipSetMode(s32 mode) {
    MainMenuPage *page;
    s32 i;
    s32 count;
    s32 slot;

    page = &gShopState->equipPage;
    if (page->step != mode) {
        page->previousStep = page->step;
        page->step = mode;
    }
    gShopState->messageDraw = 0;
    switch (mode) {
    case 2:
    case 5:
    case 6:
    case 9:
    case 10:
    case 11:
    default:
        x3_keyGuideSetStandard(7, 0);
        page->roster = (u8)gShopState->shopMode >> 2;
        x3_setSteppedTarget(&gShopState->itemFrame.fadeCards, 0x80);
        sheetClear(&gShopState->partyList);
        x3_setSteppedTarget(&page->lists[0].fade, 0);
        x3_setSteppedTarget(&page->alpha, 0);
        page->lists[1].mode = 0;
        page->lists[0].mode = 0;
        break;
    case 3:
        x3_keyGuideSetStandard(15, 0);
        x3_setSteppedTarget(&gShopState->itemFrame.fadeCards, 0);
        sheetSet(&gShopState->partyList);
        if (page->lists[0].mode != 2) {
            count = page->roster ? 6 : 5;
            x3_pagedTableSetPageSizes(&page->lists[0].table, count, 0);
            for (i = 0; i < count; i++) {
                x3_pagedTableAppend(&page->lists[0].table, (void *)i, 2);
            }
            x3_pagedTableSetTextBox(&page->lists[0].table, 0, 0xE0, 0x2F);
        }
        page->lists[0].mode = 2;
        page->lists[0].table.navOptions &= ~0x88;
        x3_setSteppedTarget(&page->lists[0].fade, 0x80);
        x3_setSteppedTarget(&page->lists[1].fade, 0);
        x3_setSteppedTarget(&page->alpha, 0x80);
        page->selectedEntry = 0;
        slot = equipSlotOf(page);
        if (slot >= 2 && slot <= 4) {
            x3_keyGuideSetStandard(15, x3_messageTextGet(0x21));
            return;
        }
        x3_keyGuideSetStandard(15, 0);
        return;
    case 4:
        x3_pagedTableSetPageSizes(&page->lists[1].table, 10, 0x20);
        x3_equipMenuTableFill(&page->lists[1].table, (s32)x3_pagedTableGetCurrentEntry(&gShopState->partyList),
                           gShopState->collectedIds, equipSlotOf(page));
        x3_tiSheetCopyFields(&page->sheet, &page->lists[1].table);
        page->lists[0].table.navOptions |= 0x88;
        page->lists[0].mode = 2;
        x3_setSteppedTarget(&page->lists[0].fade, 0);
        x3_setSteppedTarget(&page->lists[1].fade, 0x80);
        slot = equipSlotOf(page);
        x3_keyGuideSetStandard(
            15, (page->selectedEntry == 0 && ((slot >= 2 && slot <= 4) || slot == 10)) ? x3_messageTextGet(0x21) : 0);
        page->sheet.originX = CELL_GS_X(0x110);
        page->sheet.originY = CELL_GS_Y(0x89);
        page->sheet.columns = 1;
        page->sheet.rows = 10;
        page->sheet.valueColumn = 2;
        page->sheet.valueColumnB = 2;
        if (page->roster) {
            if (page->lists[0].table.cursor == 4) {
                page->sheet.cellWidthA = 0x900;
                page->sheet.cellWidthB = 0x200;
                page->sheet.cellWidthC = 0x200;
                page->sheet.title = 0;
                page->sheet.messageText = x3_messageTextGet(0xE3);
                page->sheet.textB = x3_messageTextGet(0x53);
                page->lists[1].mode = 2;
                break;
            } else if (page->lists[0].table.cursor == 5) {
                page->sheet.cellWidthA = 0x900;
                page->sheet.cellWidthB = 0x200;
                page->sheet.cellWidthC = 0x200;
                page->sheet.title = 0;
                page->sheet.messageText = x3_messageTextGet(0xEF);
                page->sheet.textB = x3_messageTextGet(0x53);
                page->lists[1].mode = 3;
                break;
            }
        }
        page->sheet.cellWidthA = 0xB00;
        page->sheet.cellWidthB = 0x200;
        page->sheet.cellWidthC = 0;
        page->sheet.title = 0;
        page->sheet.messageText = x3_messageTextGet(0x53);
        page->sheet.textB = 0;
        page->lists[1].mode = 1;
        break;
    case 7:
        x3_keyGuideSetStandard(7, 0);
        gShopState->messageDraw = x3_sceneShowMsgPairD7;
        break;
    case 8:
        slot = equipSlotOf(page);
        x3_keyGuideSetStandard(7, 0);
        gShopState->messageDraw = (slot == 5) ? x3_sceneShowMsgPairE7 : x3_sceneShowMsgPairE5;
        break;
    case 12:
        x3_keyGuideSetStandard(7, 0);
        gShopState->messageDraw = x3_sceneShowMsgPairE8;
        x3_seVoiceStartDefault(3);
        break;
    }
}

s32 x3_menuPadConfirmPressed(void);

s32 x3_menuPadCancelPressed(void);

/* Per-frame update of the equipment page: steps its fades, moves the party cursor and advances the page by its mode. */
void x3_shopEquipUpdate(void) {
    ShopState *state = gShopState;
    MainMenuPage *page = &state->equipPage;
    s32 pendingCount;
    s32 partyMoved = 0;
    s32 slot;
    s32 listMoved;
    s32 characterId;
    s32 weaponBefore;

    if (page->lists[0].mode != 0) {
        x3_pagedTableAnimateSlots(&page->lists[0].table);
    }
    if (page->lists[1].mode != 0) {
        x3_pagedTableAnimateSlots(&page->lists[1].table);
    }
    x3_stepValueTowardTarget(&page->lists[0].fade);
    x3_stepValueTowardTarget(&page->lists[1].fade);
    x3_stepValueTowardTarget(&page->alpha);
    if (page->step != 2 && page->step != 7 && page->step != 8) {
        if (x3_menuPadStatusGet()->pressed & 0xC) {
            if (x3_menuPadStatusGet()->pressed & 4) {
                partyMoved = 1;
                x3_pagedTableMoveCursor(&gShopState->partyList, -1);
                x3_seVoiceStartDefault(1);
            }
            if (x3_menuPadStatusGet()->pressed & 8) {
                partyMoved = 1;
                x3_pagedTableMoveCursor(&gShopState->partyList, 1);
                x3_seVoiceStartDefault(1);
            }
            x3_shopPartyCursorSeek(x3_menuPadStatusGet()->pressed & 4);
        }
    }

    switch (page->step) {
    case 2:
    case 5:
    case 6:
    case 9:
    case 10:
    case 11:
    default:
        listMoved = x3_pagedTableUpdate(&gShopState->partyList, &pendingCount);
        x3_pagedTableAnimateSlots(&gShopState->partyList);
        x3_helpLineSetText(x3_messageTextGet(page->roster + 0xF4));
        if (pendingCount != 0) {
            if (pendingCount > 0) {
                x3_seVoiceStartDefault(2);
                x3_shopEquipSetMode(3);
            } else {
                x3_seVoiceStartDefault(8);
                x3_shopSceneEnter(0);
            }
        } else if (x3_menuPadConfirmPressed() != 0) {
            x3_shopEquipSetMode(7);
            x3_seVoiceStartDefault(3);
        } else if (listMoved != 0) {
            x3_seVoiceStartDefault(1);
        }
        break;
    case 3:
        listMoved = x3_pagedTableUpdate(&page->lists[0].table, &pendingCount);
        x3_helpLineSetText(x3_messageTextGet(0xF2));
        if (listMoved != 0) {
            if (pendingCount == 0) {
                x3_seVoiceStartDefault(1);
            }
            slot = equipSlotOf(page);
            if (page->selectedEntry != 0 && (slot < 2 || slot > 4)) {
                page->selectedEntry = 0;
            }
            if (page->selectedEntry == 0 && (slot >= 2 && slot <= 4)) {
                x3_keyGuideSetStandard(15, x3_messageTextGet(0x21));
            } else {
                x3_keyGuideSetStandard(15, 0);
            }
        }
        slot = equipSlotOf(page);
        if (page->selectedEntry != 0) {
            if (slot < 2 || slot > 4) {
                page->selectedEntry = 0;
                x3_keyGuideSetStandard(15, 0);
            }
        } else if (((x3_menuPadStatusGet()->pressed & 0x80) != 0) && (slot >= 2 && slot <= 4)) {
            page->selectedEntry = 1;
            x3_keyGuideSetStandard(15, 0);
            x3_seVoiceStartDefault(6);
        }
        if (page->lists[1].fade.level == 0) {
            page->lists[0].table.navOptions &= ~0x40;
        }
        if (pendingCount != 0) {
            if (pendingCount > 0) {
                page->selectedEntry = 0;
                x3_shopEquipSetMode(4);
                page->lists[0].table.navOptions &= ~0x40;
                x3_seVoiceStartDefault(2);
            } else {
                if (page->selectedEntry != 0) {
                    page->selectedEntry = 0;
                    x3_keyGuideSetStandard(15, x3_messageTextGet(0x21));
                } else {
                    x3_shopEquipSetMode(2);
                    page->lists[0].table.navOptions &= ~0x40;
                }
                x3_seVoiceStartDefault(8);
            }
        }
        break;
    case 4:
        slot = equipSlotOf(page);
        if (slot == 10) {
            x3_helpLineSetText(x3_messageTextGet(0xE6));
        } else {
            x3_sheetShowFormattedMessage(gShopState->sheetText, slot);
        }
        if (x3_pagedTableUpdate(&page->lists[1].table, &pendingCount) != 0 && pendingCount == 0) {
            x3_seVoiceStartDefault(1);
        }
        if (partyMoved != 0) {
            x3_equipMenuTableFill(&page->lists[1].table, (s32)x3_pagedTableGetCurrentEntry(&gShopState->partyList),
                               gShopState->collectedIds, equipSlotOf(page));
        }
        listMoved = x3_pagedTableUpdate(&page->lists[0].table, &pendingCount);
        if (listMoved != 0 && pendingCount == 0) {
            x3_shopEquipSetMode(4);
            x3_seVoiceStartDefault(1);
            if (page->selectedEntry == 0) {
                slot = equipSlotOf(page);
                x3_keyGuideSetStandard(15, ((slot >= 2 && slot <= 4) || slot == 10) ? x3_messageTextGet(0x21) : 0);
            }
        }
        x3_tiSheetCopyTrailingField(&page->sheet, &page->lists[1].table);
        slot = equipSlotOf(page);
        if (page->selectedEntry != 0) {
            if ((slot < 2 || slot > 4) && slot != 10) {
                page->selectedEntry = 0;
                x3_keyGuideSetStandard(15, 0);
            }
        } else if (((x3_menuPadStatusGet()->pressed & 0x80) != 0) && ((slot >= 2 && slot <= 4) || slot == 10)) {
            page->selectedEntry = 1;
            x3_keyGuideSetStandard(15, 0);
            x3_seVoiceStartDefault(6);
        }
        if (x3_menuPadConfirmPressed() != 0 && page->lists[1].table.filledEntryCount != 0) {
            weaponBefore = 0;
            characterId = (s32)x3_pagedTableGetCurrentEntry(&gShopState->partyList);
            if (slot == 5) {
                weaponBefore = x3_equipSlotGet(characterId, 6)[0];
            }
            if (x3_equipSlotCommand(characterId, slot, (s32)x3_pagedTableGetCurrentEntry(&page->lists[1].table)) != 0) {
                x3_seVoiceStartDefault(2);
                x3_gShopEquipChanged = 1;
                x3_tiSheetCopyTrailingField(&page->sheet, &page->lists[1].table);
                if (slot == 9) {
                    if (x3_unitSkillsClear(characterId) != 0) {
                        x3_shopEquipSetMode(8);
                    }
                } else if (slot == 5) {
                    if (weaponBefore != x3_equipSlotGet(characterId, 6)[0]) {
                        x3_shopEquipSetMode(8);
                    }
                }
                x3_equipPairSlotOpenStore(&gShopState->pairSlotOpen, characterId);
            } else {
                x3_seVoiceStartDefault(3);
            }
            break;
        }
        if (x3_menuPadCancelPressed() != 0) {
            if (page->selectedEntry != 0) {
                page->selectedEntry = 0;
                x3_keyGuideSetStandard(15, ((slot >= 2 && slot <= 4) || slot == 10) ? x3_messageTextGet(0x21) : 0);
            } else if (gShopState->pairSlotOpen != 0) {
                x3_shopEquipSetMode(12);
            } else {
                x3_shopEquipSetMode(3);
                page->lists[0].table.navOptions |= 0x40;
            }
            x3_seVoiceStartDefault(8);
            break;
        }
        if (x3_padButtonPressedIf(gShopState->pairSlotOpen) != 0) {
            x3_shopEquipSetMode(12);
        }
        break;
    case 7:
        if (x3_menuPadConfirmPressed() != 0 || x3_menuPadCancelPressed() != 0) {
            x3_seVoiceStartDefault(8);
            x3_shopEquipSetMode(2);
        }
        break;
    case 8:
        if (x3_menuPadConfirmPressed() != 0 || x3_menuPadCancelPressed() != 0) {
            x3_seVoiceStartDefault(8);
            x3_shopEquipSetMode(4);
        }
        break;
    case 12:
        if (x3_menuPadConfirmPressed() != 0 || x3_menuPadCancelPressed() != 0) {
            x3_seVoiceStartDefault(8);
            x3_shopEquipSetMode(4);
        }
        break;
    }
}

/* Draws the party panel of the equipment page at the given alpha (low byte) from the state's equipPage, partyList and
 * savedStats through equipPageDrawPanel. */
void x3_shopPartyPanelDraw(s32 alpha) {
    x3_equipPageDrawPanel(alpha & 0xFF, &gShopState->equipPage, &gShopState->partyList, &gShopState->savedStats);
}

extern s8 x3_gVsyncsPerFrame;

void x3_partyResourcesUpdate();

s32 x3_memPoolInit(s32, s32);

s32 x3_memPoolReset();

s32 x3_shopOpenAndRun();

/* Opens the shop: runs shopOpenAndRun with one vsync per frame and a private pool, then calls partyResourcesUpdate when
 * gShopEquipChanged (an equip command succeeded) is set. Returns the result of the shop. */
s32 x3_shopOpenGuarded(s32 shopNumber) {
    s32 result;
    s32 savedVsyncs;

    savedVsyncs = x3_gVsyncsPerFrame;
    x3_gVsyncsPerFrame = 1;
    x3_memPoolInit(0x980000, 0x100000);
    result = x3_shopOpenAndRun(shopNumber);
    x3_pagedTablePoolShutdown();
    x3_memPoolReset();
    x3_gVsyncsPerFrame = savedVsyncs;
    if (x3_gShopEquipChanged != 0) {
        x3_partyResourcesUpdate();
    }
    return result;
}

void x3_shopScreenDestroy();

s32 x3_shopScreenRun();

/* Opens the shop with the given shop number, plays sound 0xB, runs it and closes it; returns -1 when shopScreenInit
 * fails, else 1 when something was bought or sold. */
s32 x3_shopOpenAndRun(s32 shopNumber) {
    s32 result;

    if (x3_shopScreenInit(shopNumber) == 0) {
        return -1;
    }
    x3_seVoiceStartDefault(0xB);
    result = x3_shopScreenRun();
    x3_shopScreenDestroy();
    return result;
}

/* Draws the blended info box at (x, y) with two horizontal rules inside it. */
void x3_shopInfoBoxDraw(s32 x, s32 y) {
    FontRect rect;

    rect.left = CELL_GS_X(x);
    rect.top = CELL_GS_Y(y);
    rect.right = CELL_GS_X(x + 0xBF);
    rect.bottom = CELL_GS_Y(y + 0x3F);
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&rect, 2, 0x73312A29, 1);
    rect.top += 352;
    x3_fontQueueColorState(0x73423732);
    x3_fontQueueLine(rect.left + 32, rect.top, rect.right - 32, rect.top);
    rect.top += 288;
    x3_fontQueueLine(rect.left + 32, rect.top, rect.right - 32, rect.top);
}

typedef struct ShopStatRow {
    u8 *textId;
    s32 oldValue;
    s32 newValue;
} ShopStatRow;

typedef struct ShopStatView {
    u8 unk000[0x340];
    PagedTable commandMenu;
    PagedTable slotKinds;
    PagedTable itemList;
    PagedTable partyList;
    u8 unmodeled_430[0x450 - 0x430];
    u8 menuFade;
    u8 unk1105[3];
    short panelFade;
    u8 unk110A[2];
    short cardsFade;
    u8 unk1114[0xE];
    u8 unmodeled_468[0x5FA - 0x468];
    u16 fadeLevel;
    u8 unk532[0x4];
    ShopStatRow statRows[8];
    s32 statRowCount;
    void (*onFinish)(void);
    u8 unk640[0x358];
    u8 mode;
    u8 subState;
    u8 shopMode;
    u8 unk9C3[5];
    u16 fadePhase;
} ShopStatView;

void x3_fontDrawRotatedSpriteU160(s16 *rect, s32 a1, s32 a2, s32 a3);

/* Compares the stats of a character with and without an item equipped in a slot: collects the (up to 8) rows whose old
 * and new value differ, then draws the stat comparison table. */
void x3_shopStatCompareDraw(s32 character, s32 equipSlot, s32 index) {
    s32 bailOut;
    s32 characterBit;
    s32 category;
    unsigned int categoryIndex;
    ItemData *item = 0;
    StatDelta *statDeltas;
    BattleStats *newStats;
    s32 i;
    s32 row;
    s32 k;
    FontRect rect;
    BattleStats *characterStats;

    bailOut = 0;
    characterBit = 0;
    ((ShopStatView *)gShopState)->statRowCount = 0;
    category = x3_slotKindResolve(equipSlot);
    categoryIndex = category - 1;
    if (categoryIndex >= 7) {
        bailOut = 1;
    } else {
        item = x3_itemDataGet(category, index);
        if (item == 0) {
            bailOut = 1;
        } else if (character == 0) {
            bailOut = 1;
        } else {
            characterBit = 1 << (character - 1);
        }
    }
    if (!bailOut && index && (characterBit & item->equipment.characterMask) != 0) {
        s32 oldEquipped;
        s32 pairedEquipped = 0;
        s32 savedHp = 0;
        s32 savedEp = 0;
        s32 needsRestore = 1;

        characterStats = x3_battleEntrySlot(character);
        gShopState->savedStats = *x3_unitGetValueById(character);
        oldEquipped = x3_equipSlotGet(character, equipSlot)[0];
        if (equipSlot == 5) {
            pairedEquipped = x3_equipSlotGet(character, 6)[0];
        }
        if (equipSlot == 6) {
            pairedEquipped = x3_equipSlotGet(character, 5)[0];
            needsRestore = x3_equipDescriptorGet(pairedEquipped)->pairedItemId == 0;
        }
        if (needsRestore != 0) {
            savedHp = characterStats->hp;
            savedEp = characterStats->ep;
            x3_equipSlotItemSet(character, equipSlot, index, 0);
        }
        statDeltas = item->equipment.deltas;
        newStats = x3_unitGetValueById(character);

        for (index = 0; index < 11; index++) {
            s32 label = 0;
            s32 oldValue = 0;
            s32 newValue = 0;
            s32 matched = 0;

            switch (index) {
            case 0:
                label = x3_messageTextGet(0x3D);
                oldValue = gShopState->savedStats.maxHp;
                newValue = newStats->maxHp;
                break;
            case 1:
                label = x3_messageTextGet(character >= 13 ? 0x4C : 0x3E);
                newValue = newStats->maxEp;
                oldValue = gShopState->savedStats.maxEp;
                break;
            case 2:
                label = x3_messageTextGet(character >= 13 ? 0x4E : 0x41);
                newValue = newStats->physAttack;
                oldValue = gShopState->savedStats.physAttack;
                break;
            case 3:
                label = x3_messageTextGet(character >= 13 ? 0x4F : 0x42);
                newValue = newStats->physDefence;
                oldValue = gShopState->savedStats.physDefence;
                break;
            case 4:
                label = x3_messageTextGet(0x46);
                newValue = newStats->magAttack;
                oldValue = gShopState->savedStats.magAttack;
                break;
            case 5:
                label = x3_messageTextGet(0x47);
                newValue = newStats->magDefence;
                oldValue = gShopState->savedStats.magDefence;
                break;
            case 6:
                label = x3_messageTextGet(0x5E);
                newValue = newStats->maxBreak;
                oldValue = gShopState->savedStats.maxBreak;
                break;
            case 7:
                label = x3_messageTextGet(0x43);
                newValue = newStats->hitRate;
                oldValue = gShopState->savedStats.hitRate;
                break;
            case 8:
                label = x3_messageTextGet(0x44);
                newValue = newStats->evadeRate;
                oldValue = gShopState->savedStats.evadeRate;
                break;
            case 9:
                label = x3_messageTextGet(0x45);
                newValue = newStats->speed;
                oldValue = gShopState->savedStats.speed;
                break;
            case 10:
                label = x3_messageTextGet(0x48);
                newValue = newStats->critRate;
                oldValue = gShopState->savedStats.critRate;
                break;
            }
            if (oldValue != newValue) {
                matched = 1;
            } else if (categoryIndex < 2) {
                for (k = 0; k < 4; k++) {
                    if (index >= 2 && statDeltas[k].kind == index - 1) {
                        matched = 1;
                        break;
                    }
                }
            } else if (category == 4 && index == 0) {
                matched = 1;
            } else if (category == 5 && index == 1) {
                matched = 1;
            }
            if (matched != 0) {
                ((ShopStatView *)gShopState)->statRows[((ShopStatView *)gShopState)->statRowCount].textId = (u8 *)label;
                ((ShopStatView *)gShopState)->statRows[((ShopStatView *)gShopState)->statRowCount].oldValue = oldValue;
                ((ShopStatView *)gShopState)->statRows[((ShopStatView *)gShopState)->statRowCount].newValue = newValue;
                ((ShopStatView *)gShopState)->statRowCount++;
                if (((ShopStatView *)gShopState)->statRowCount >= 8) {
                    break;
                }
            }
        }
        if (needsRestore != 0) {
            x3_equipSlotItemSet(character, equipSlot, oldEquipped, 0);
            if (equipSlot == 5) {
                x3_equipSlotItemSet(character, 6, pairedEquipped, 0);
            }
            if (equipSlot == 6) {
                x3_equipSlotItemSet(character, 5, pairedEquipped, 0);
            }
            characterStats->hp = savedHp;
            characterStats->ep = savedEp;
        }
    }

    if (((ShopStatView *)gShopState)->statRowCount <= 0) {
        ((ShopStatView *)gShopState)->statRows[0].textId = 0;
        ((ShopStatView *)gShopState)->statRowCount = 1;
    }
    rect.left = (s16)0x80F8;
    rect.top = 0x7898;
    rect.right = (s16)0x8EF8;
    rect.bottom = ((((ShopStatView *)gShopState)->statRowCount * 17 + 0x79A) << 4) + 8;
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&rect, 2, 0x73312A29, 1);
    rect.top += 0x70;
    for (row = 0; row < ((ShopStatView *)gShopState)->statRowCount + 1; row++) {
        x3_fontQueueColorState(0x73423732);
        x3_fontQueueLine((rect.left + 0x20) & 0xFFFF, rect.top, (rect.right - 0x20) & 0xFFFF, rect.top);
        rect.top += 0x110;
    }

    rect.top = 0x7938;
    for (row = 0; row < ((ShopStatView *)gShopState)->statRowCount; row++) {
        if (((ShopStatView *)gShopState)->statRows[row].textId != 0) {
            x3_fontQueueColorState(0x80545934);
            x3_xglFontDrawStringScaled((rect.left + 0x70) & 0xFFFF, rect.top,
                                    ((ShopStatView *)gShopState)->statRows[row].textId, 0xD);
            rect.right = rect.left + 0x7E0;
            rect.bottom = rect.top;
            x3_fontDrawRotatedSpriteU160(&rect.right, 1, 0x110, 0xD0);
            x3_fontQueueColorState(0x80626262);
            x3_xglFontDrawDigits((rect.left + 0x710) & 0xFFFF, (rect.top - 0x20) & 0xFFFF,
                              ((ShopStatView *)gShopState)->statRows[row].oldValue, 0x10);
            if (((ShopStatView *)gShopState)->statRows[row].newValue >
                ((ShopStatView *)gShopState)->statRows[row].oldValue) {
                x3_fontQueueColorState(0x80713F37);
            } else if (((ShopStatView *)gShopState)->statRows[row].newValue <
                       ((ShopStatView *)gShopState)->statRows[row].oldValue) {
                x3_fontQueueColorState(0x8016164A);
            }
            x3_xglFontDrawDigits((rect.left + 0xCF0) & 0xFFFF, (rect.top - 0x20) & 0xFFFF,
                              ((ShopStatView *)gShopState)->statRows[row].newValue, 0x10);
        }
        rect.top += 0x110;
    }
}

void x3_xglFontFlush(void);

void x3_fontQueueSpriteReset(void);

void x3_shopPanelDraw(s32 alpha);

void x3_keyGuideDrawAt(s32 value);

/* Draws one frame of the shop: fade alpha from screenFade, the top menu, list panel, party cards, help window, key
 * guide and the help bar of the scene, then the onFinish callback. */
void x3_shopScreenDraw(void) {
    x3_xglFontFlush();
    x3_xglFontSetDigitStep(10);
    x3_xglFontSetAlphaScale(128);
    x3_fontQueueSpriteReset();
    x3_xglFontSetAlphaScale(
        ((ShopStatView *)gShopState)->fadePhase < 16 ? (u8)(((ShopStatView *)gShopState)->fadePhase << 3) : 128);
    /* shardFieldUpdate takes the ShardField view of the same block */
    x3_shardFieldUpdate((ShardField *)&gShopState->shardBlock);
    x3_xglFontSetAlphaScale(128);
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80808080);
    x3_xglFontSetAlphaScale(((ShopStatView *)gShopState)->menuFade);
    if (((ShopStatView *)gShopState)->fadePhase >= 57) {
        x3_pagedTableDrawPage(&((ShopStatView *)gShopState)->commandMenu, 16, 47,
                           (((ShopStatView *)gShopState)->fadePhase - 56) << 1);
    }
    if (((ShopStatView *)gShopState)->fadePhase >= 21) {
        x3_xglFontSetAlphaScale(((ShopStatView *)gShopState)->fadePhase < 36
                                 ? (u8)((((ShopStatView *)gShopState)->fadePhase - 20) << 3)
                                 : 128);
        x3_xglFontSetAlphaScale(128);
    }
    x3_xglFontResetState();
    if (((ShopStatView *)gShopState)->panelFade != 0) {
        x3_shopPanelDraw(((ShopStatView *)gShopState)->panelFade);
    }
    if (((ShopStatView *)gShopState)->mode == 7) {
        ShopStatView *state = ((ShopStatView *)gShopState);

        state->fadeLevel += (s8)x3_gVsyncsPerFrame << 4;
        if ((short)state->fadeLevel >= 128) {
            state->fadeLevel = 128;
        }
        x3_shopPartyPanelDraw((u8)state->fadeLevel);
    }
    if (((ShopStatView *)gShopState)->cardsFade != 0) {
        x3_xglFontResetState();
        x3_xglFontSetAlphaScale((u8)((ShopStatView *)gShopState)->cardsFade);
        x3_rosterCardsDraw(239, (((ShopStatView *)gShopState)->shopMode >> 2) & 1,
                        &((ShopStatView *)gShopState)->partyList, 0);
    }
    x3_xglFontSetAlphaScale(128);
    if (((ShopStatView *)gShopState)->fadePhase >= 49) {
        x3_xglFontSetAlphaScale(((ShopStatView *)gShopState)->fadePhase < 64
                                 ? (u8)((((ShopStatView *)gShopState)->fadePhase - 48) << 3)
                                 : 128);
        x3_helpLineDrawRow(415);
        x3_xglFontSetAlphaScale(128);
    }
    if (((ShopStatView *)gShopState)->fadePhase >= 81) {
        x3_xglFontSetAlphaScale(((ShopStatView *)gShopState)->fadePhase < 96
                                 ? (u8)((((ShopStatView *)gShopState)->fadePhase - 80) << 3)
                                 : 128);
        x3_keyGuideDrawAt(398 - x3_helpLineGetOffset());
    }
    x3_xglFontSetAlphaScale(
        ((ShopStatView *)gShopState)->fadePhase < 16 ? (u8)(((ShopStatView *)gShopState)->fadePhase << 3) : 128);
    switch (((ShopStatView *)gShopState)->mode) {
    case 0: x3_helpBarDraw(0, 11, x3_messageTextGet(120), 0); break;
    default:
        x3_helpBarDraw(0, 11, x3_messageTextGet((s32)x3_pagedTableGetCurrentEntry(&((ShopStatView *)gShopState)->commandMenu)),
                    0);
        break;
    case 7: x3_helpBarDraw(0, 11, x3_messageTextGet(3), 0); break;
    }
    if (gShopState->messageDraw != 0) {
        gShopState->messageDraw();
    }
    x3_xglFontSetAlphaScale(128);
}

typedef struct ShopFrameView {
    u8 unk000[0x37C];
    PagedTable slotKinds; /* 0x37C */
    PagedTable itemList;  /* 0x3B8 */
    PagedTable partyList; /* 0x3F4 */
    TiFrameSheet frame;   /* 0x430 */
    u8 unmodeled_450[0x45C - 0x450];
    ChoicePrompt prompt; /* 0x45C */
    u8 unk468[0xE8];
    u8 unk550[0x471];
    u8 rowMode;    /* 0x9C1 */
    s8 shopMode;   /* 0x9C2 */
    u8 category;   /* 0x9C3 */
    u8 scaleMode;  /* 0x9C4 */
    u8 colourMode; /* 0x9C5 */
    s16 rowStep;   /* 0x9C6 */
} ShopFrameView;

u32 x3_colorBlendAverageAlpha(u32 colorA, u32 colorB, int alpha);

void x3_xglFontPrintShadowEffect(s32 r, s32 g, s32 b);

void x3_xglFontPrintScaleEscape(s32 value);

void x3_xglFontSetColor(s32 r, s32 g, s32 b);

void x3_sheetFrameSetCellAlpha(TiFrameSheet *sheet, s32 index, u64 alpha);

void x3_fontDrawSprite16(s32 x, s32 y);

/* Draws the list panel: the item list, the money, the owned count and price of the current item and the quantity panel;
 * when shopMode bit 2 is set it also draws the party strip and the stat comparison through shopStatCompareDraw. */
void x3_shopPanelDraw(s32 alpha) {
    ScreenPoint pos;
    ScreenPoint glyphPos;
    ScreenPoint rectPos;
    s32 i;
    s32 money;
    u32 colour;
    s32 itemId;
    s32 ownedCount;
    s32 quantitySign;
    s32 unitPrice;
    s32 newCount;
    ItemData *itemData;
    s32 newMoney;
    s32 glyphFlag;
    s32 characterId;
    s32 characterIdAgain;
    s32 character;
    s32 slotKind;
    s32 selectedItem;
    s32 fadeByte;
    s32 itemLimit;

    money = x3_itemCountGet(10, 0);
    if (((ShopFrameView *)gShopState)->shopMode & 1) {
        ((ShopFrameView *)gShopState)->frame.messageText = x3_messageTextGet(86);
    } else {
        ((ShopFrameView *)gShopState)->frame.messageText = x3_messageTextGet(85);
    }
    ((ShopFrameView *)gShopState)->frame.entryCount = ((ShopFrameView *)gShopState)->itemList.filledEntryCount;
    ((ShopFrameView *)gShopState)->frame.scrollEntry = ((ShopFrameView *)gShopState)->itemList.firstVisible;
    x3_fontQueueColorState(0x80808080);
    x3_xglFontSetAlphaScale(alpha & 0xFF);
    x3_sheetFrameDrawGrid(&((ShopFrameView *)gShopState)->frame);
    x3_sheetFrameDrawBox(&((ShopFrameView *)gShopState)->frame);

    for (i = 0; i < ((ShopFrameView *)gShopState)->itemList.filledEntryCount; i++) {
        colour = x3_pagedTableGetSlotByte(&((ShopFrameView *)gShopState)->itemList, i);
        if (x3_sheetFramePosition(&pos, &((ShopFrameView *)gShopState)->frame, i) != 0) {
            fadeByte = (colour < 0x11);
            colour = 0x80767B5D;
            if (fadeByte) {
                colour = 0x80626262;
            }
            itemId = (s32)x3_pagedTableGetEntryAt(&((ShopFrameView *)gShopState)->itemList, i);
            if (((ShopFrameView *)gShopState)->rowMode == 0) {
                x3_sheetFrameSetCellAlpha(&((ShopFrameView *)gShopState)->frame, i,
                                       (x3_pagedTableGetSlotByte(&((ShopFrameView *)gShopState)->itemList, i) >> 1) &
                                           0xFF);
            } else {
                x3_sheetFrameDrawHighlight(&((ShopFrameView *)gShopState)->frame, i,
                                        (i == ((ShopFrameView *)gShopState)->itemList.cursor) ? 0x5AF98980 : 0xF98980);
                if (i == ((ShopFrameView *)gShopState)->itemList.cursor) {
                    colour = 0x80785C5A;
                }
            }
            if (x3_pagedTableGetKeyAt(&((ShopFrameView *)gShopState)->itemList, i) & 0x100) {
                colour = x3_colorBlendAverageAlpha(colour, 0, 0x80);
            }
            x3_sheetFrameDrawText(&((ShopFrameView *)gShopState)->frame, i, colour,
                               x3_itemTextGet(((ShopFrameView *)gShopState)->category, itemId, 0));
            if (((ShopFrameView *)gShopState)->shopMode & 1) {
                x3_sheetFrameDrawValue(&((ShopFrameView *)gShopState)->frame, i, colour,
                                    x3_itemCountGet(((ShopFrameView *)gShopState)->category, itemId));
            } else {
                x3_sheetFrameDrawValue(&((ShopFrameView *)gShopState)->frame, i, colour,
                                    x3_itemPriceGet(((ShopFrameView *)gShopState)->category,
                                                 x3_itemDataGet(((ShopFrameView *)gShopState)->category, itemId)));
            }
        }
    }

    x3_xglFontResetState();
    for (i = 0; i < ((ShopFrameView *)gShopState)->itemList.filledEntryCount; i++) {
        if (x3_sheetFramePosition(&pos, &((ShopFrameView *)gShopState)->frame, i) != 0) {
            if ((((ShopFrameView *)gShopState)->shopMode & 1) == 0) {
                itemId = (s32)x3_pagedTableGetEntryAt(&((ShopFrameView *)gShopState)->itemList, i);
                if (x3_shopItemIsNew(((ShopFrameView *)gShopState)->category, itemId) != 0) {
                    x3_fontQueueColorState(((unsigned long long)(80 - ((x3_menuPulseMidGet() >> 1) & 0xFF)) << 24) |
                                        0x1E6A69);
                    x3_xglFontDrawStringScaled((pos.x + 0xFF00) & 0xFFFF, (pos.y + 0x40) & 0xFFFF, x3_messageTextGet(122),
                                            14);
                }
            }
        }
    }

    itemId = 0;
    ownedCount = 0;
    if (((ShopFrameView *)gShopState)->itemList.filledEntryCount != 0) {
        itemId = (s32)x3_pagedTableGetCurrentEntry(&((ShopFrameView *)gShopState)->itemList);
        ownedCount = x3_itemCountGet(((ShopFrameView *)gShopState)->category, itemId);
        if (!(((ShopFrameView *)gShopState)->shopMode & 1)) {
            if (((ShopFrameView *)gShopState)->shopMode & 2) {
                ownedCount += x3_equipItemWearerCount(((ShopFrameView *)gShopState)->category, itemId);
            }
        }
    }

    itemData = x3_shopCurrentItemData();
    if (((ShopFrameView *)gShopState)->category == 3) {
        x3_fontQueueColorState(0x80284680);
    } else {
        x3_fontQueueColorState(0x80626262);
    }
    if (((ShopFrameView *)gShopState)->shopMode & 4) {
        x3_entryTextBoxTallDrawKeepColour(16, 298, x3_itemTextGet(((ShopFrameView *)gShopState)->category, itemId, 1), 253);
    } else {
        x3_entryTextBoxDrawKeepColour(16, 298, x3_itemTextGet(((ShopFrameView *)gShopState)->category, itemId, 1), 253);
    }
    if (((ShopFrameView *)gShopState)->scaleMode == 2) {
        x3_xglFontSetColorScale(64);
    }
    x3_shopInfoBoxDraw(305, 264);
    x3_shopInfoBoxDraw(305, 327);
    x3_fontQueueColorState(0x80545934);

    if ((((ShopFrameView *)gShopState)->shopMode & 1) && ((ShopFrameView *)gShopState)->rowMode == 0) {
        x3_xglFontDrawStringScaled(0x8378, 0x82F8, x3_messageTextGet(85), 13);
    } else {
        x3_xglFontDrawStringScaled(0x8378, 0x82F8, x3_messageTextGet(86), 13);
    }
    x3_xglFontDrawStringScaled(0x8378, 0x86E8, x3_messageTextGet(87), 13);
    if (((ShopFrameView *)gShopState)->rowMode != 0) {
        x3_xglFontDrawStringScaled(0x8378, 0x8538, x3_messageTextGet(88), 13);
        x3_xglFontDrawStringScaled(0x8378, 0x8928, x3_messageTextGet(89), 13);
    }

    x3_fontQueueColorState(0x80626262);
    if ((((ShopFrameView *)gShopState)->shopMode & 1) && ((ShopFrameView *)gShopState)->rowMode == 0) {
        if (itemId != 0) {
            x3_xglFontDrawDigits(0x8DD8, 0x82C8, x3_itemPriceGet(((ShopFrameView *)gShopState)->category, itemData) >> 1, 16);
        }
    } else if (itemId != 0) {
        x3_xglFontDrawDigits(0x8998, 0x82C8, ownedCount, 16);
    }
    x3_xglFontDrawDigits(0x8DD8, 0x86B8, money, 16);

    if (((ShopFrameView *)gShopState)->rowMode != 0) {
        quantitySign = 1;
        unitPrice = x3_itemPriceGet(((ShopFrameView *)gShopState)->category, itemData);
        itemLimit = shopItemCountLimit(((ShopFrameView *)gShopState)->category, itemId);
        if (((ShopFrameView *)gShopState)->shopMode & 1) {
            quantitySign = -1;
            unitPrice >>= 1;
        }
        newCount = ((ShopFrameView *)gShopState)->rowStep * quantitySign + ownedCount;
        if (newCount < 0) {
            newCount = 0;
        } else if (itemLimit < newCount) {
            newCount = itemLimit;
        }
        x3_xglFontPrintShadowEffect(0, 0, 0);
        x3_xglFontPrintScaleEscape(13);
        x3_xglFontSetColor(98, 98, 98);
        x3_xglFontDrawDigits(0x8998, 0x8518, newCount, 16);
        newMoney = money - unitPrice * ((ShopFrameView *)gShopState)->rowStep * quantitySign;
        if (newMoney > 0x5F5E0FF) {
            newMoney = 0x5F5E0FF;
        }
        x3_xglFontDrawDigits(0x8DD8, 0x8908, newMoney, 16);
        x3_xglFontPrintIndexed(371, 351, (((ShopFrameView *)gShopState)->shopMode & 1) ? "+" : "-");
        x3_xglFontDrawDigits(0x8DD8, 0x87E8, unitPrice * ((ShopFrameView *)gShopState)->rowStep, 16);
        if (((ShopFrameView *)gShopState)->rowMode == 1) {
            x3_fontQueueColorState(((unsigned long long)(((x3_menuPulseFastGet() >> 2) & 0xFF) + 32) << 24) | 0xE3FF5F);
        } else {
            x3_fontQueueColorState(0x73F98980);
        }
        x3_highlightBarDraw(0x8588, 0x83D8, 1600, 304);
        if (((ShopFrameView *)gShopState)->rowMode == 1) {
            x3_fontQueueColorState(0x80767B5D);
        } else {
            x3_fontQueueColorState(0x80785C5A);
        }
        x3_xglFontDrawDigits(0x8998, 0x83F8, ((ShopFrameView *)gShopState)->rowStep, 16);
        if (((ShopFrameView *)gShopState)->rowMode == 1) {
            x3_xglFontSetColor(93, 123, 118);
        } else {
            x3_xglFontSetColor(90, 92, 120);
        }
        x3_xglFontPrintIndexed(371, 288, (((ShopFrameView *)gShopState)->shopMode & 1) ? "-" : "+");
    }

    if (((ShopFrameView *)gShopState)->shopMode & 2) {
        glyphPos.y = 0x7498;
        {
            s32 left = 0x80F8 + ((7 - ((ShopFrameView *)gShopState)->partyList.filledEntryCount) << 8);
            glyphPos.x = left;
        }
        for (i = 0; i < ((ShopFrameView *)gShopState)->partyList.filledEntryCount; i++) {
            glyphFlag = x3_pagedTableGetFlagByte(&((ShopFrameView *)gShopState)->partyList, i);
            x3_fontQueueColorState(
                (glyphFlag | (((unsigned long long)glyphFlag << 16) | ((unsigned long long)glyphFlag << 8))) |
                ((unsigned long long)0x80 << 24));
            characterId = (s32)x3_pagedTableGetEntryAt(&((ShopFrameView *)gShopState)->partyList, i);
            x3_portraitDrawFull(&glyphPos, characterId);
            characterIdAgain = (s32)x3_pagedTableGetEntryAt(&((ShopFrameView *)gShopState)->partyList, i);
            if (x3_equipItemIsWorn(characterIdAgain, ((ShopFrameView *)gShopState)->category, itemId) != 0) {
                x3_fontQueueColorState(0x80808080);
                x3_fontDrawSprite16(glyphPos.x, glyphPos.y);
            }
            if (((ShopFrameView *)gShopState)->colourMode >= 2) {
                fadeByte = x3_pagedTableGetSlotByte(&((ShopFrameView *)gShopState)->partyList, i);
                x3_fontQueueColorState(((unsigned long long)(u8)fadeByte << 24) | 0x808080);
                rectPos.x = glyphPos.x + 0x70;
                rectPos.y = glyphPos.y - 0x100;
                x3_fontDrawRotatedSpriteU232(&rectPos, 2, 304, 384);
            }
            glyphPos.x += 0x200;
        }
        character = (s32)x3_pagedTableGetCurrentEntry(&((ShopFrameView *)gShopState)->partyList);
        slotKind = (s32)x3_pagedTableGetCurrentEntry(&((ShopFrameView *)gShopState)->slotKinds);
        if (((ShopFrameView *)gShopState)->itemList.filledEntryCount != 0) {
            selectedItem = (s32)x3_pagedTableGetCurrentEntry(&((ShopFrameView *)gShopState)->itemList);
        } else {
            selectedItem = 0;
        }
        x3_shopStatCompareDraw(character, slotKind, selectedItem);
        x3_pagedTableDrawCellRow(142, 47, &((ShopFrameView *)gShopState)->slotKinds);
    }

    x3_xglFontResetState();
    x3_choicePromptDraw(&((ShopFrameView *)gShopState)->prompt, 0, 174);
    if (((ShopFrameView *)gShopState)->scaleMode == 2) {
        x3_xglFontSetColorScale(128);
        if (((ShopFrameView *)gShopState)->itemList.filledEntryCount == 0) {
            x3_poolEntryListDraw(272, 42, ((ShopFrameView *)gShopState)->category, 0);
        } else {
            x3_poolEntryListDraw(272, 42, ((ShopFrameView *)gShopState)->category,
                              (s32)x3_pagedTableGetCurrentEntry(&((ShopFrameView *)gShopState)->itemList));
        }
    }
}

extern u8 x3_gEquipKindTypes[];

/* Sets the given bits in the table flags. */
static inline void tableSetFlags(PagedTable *table, s32 flagBits) {
    table->flags |= flagBits;
}

typedef struct ShopStateRef {
    ShopState *state;
} ShopStateRef;

/* Returns the shop state gShopState, read through ShopStateRef. */
static inline ShopState *shopState(void) {
    return ((ShopStateRef *)&gShopState)->state;
}

/* Builds the item list of the shop for the current mode and slot kind: takes the shop table or the held items and keeps
 * the entries the mode allows. The cursor is restored when restoreFlag is 0; unusedArg is kept because callers pass it.
 */
void x3_shopListBuild(s32 unusedArg, s32 restoreFlag) {
    s32 savedCursor = 0;
    s32 savedTop = 0;
    s32 money;
    s32 listSize;
    u8 *listItems;
    s32 i;
    s32 visibleRows;

    money = x3_itemCountGet(10, 0);
    switch ((u8)gShopState->shopMode) {
    default:
    case 0:
    case 4:
    case 5:
        gShopState->category = 0;
        listSize = gShopTable->counts[gShopState->category];
        listItems = &gShopTable->entries[gShopTable->offsets[gShopState->category]];
        break;
    case 1:
        gShopState->category = 0;
        listSize = x3_inventoryHeldItemsCollect(gShopState->collectedIds, gShopState->category);
        listItems = gShopState->collectedIds;
        break;
    case 2:
    case 6:
        gShopState->category = x3_slotKindResolve((s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds));
        listSize = gShopTable->counts[gShopState->category];
        listItems = &gShopTable->entries[gShopTable->offsets[gShopState->category]];
        break;
    case 3:
    case 7:
        gShopState->category = x3_slotKindResolve((s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds));
        listSize = x3_inventoryHeldItemsCollect(gShopState->collectedIds, gShopState->category);
        listItems = gShopState->collectedIds;
        break;
    }
    if (restoreFlag == 0) {
        savedCursor = gShopState->itemList.cursor;
        savedTop = gShopState->itemList.firstVisible;
    }
    if (gShopState->shopMode & 2) {
        visibleRows = (gShopState->shopMode & 4) ? 7 : 8;
    } else {
        visibleRows = 10;
    }
    x3_pagedTableSetPageSizes(&gShopState->itemList, visibleRows, (gShopState->shopMode & 2) == 0 ? 0x30 : 0x20);
    for (i = 0; i < listSize; i++) {
        s32 itemKey = listItems[i];
        s32 appendFlags = 0;
        s32 itemCategory = gShopState->category;
        s32 ownedLimit = shopItemCountLimit(itemCategory, itemKey);

        if (itemCategory == 3) {
            ItemData *item = x3_itemDataGet(3, itemKey);

            if (item->equipment.equipType !=
                x3_gEquipKindTypes[(s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds) - 2]) {
                continue;
            }
        }
        if (gShopState->category == 1) {
            if (itemKey >= 108) {
                if (gShopState->shopMode & 4) {
                    goto checkKind;
                }
                continue;
            } else {
                if (!(gShopState->shopMode & 4)) {
                    goto append;
                }
                continue;
            }
        checkKind:
            if ((s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds) == 5 &&
                x3_equipDescriptorGet(itemKey)->flags != 1) {
                continue;
            }
            if ((s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds) == 6 &&
                x3_equipDescriptorGet(itemKey)->flags != 0) {
                continue;
            }
        }
    append:
        if (gShopState->shopMode & 1) {
            if (gShopState->category == 0) {
                if (x3_itemDataGet(0, itemKey)->consumable.readyFlags & 0x20) {
                    continue;
                }
            } else {
                if (x3_itemDataGet(gShopState->category, itemKey)->equipment.flags & ITEM_NOT_SELLABLE) {
                    continue;
                }
            }
        } else {
            s32 ownedCount = x3_itemCountGet(gShopState->category, itemKey);

            if (gShopState->shopMode & 2) {
                ownedCount += x3_equipItemWearerCount(gShopState->category, itemKey);
            }
            if (money < x3_itemPriceGet(gShopState->category, x3_itemDataGet(gShopState->category, itemKey)) ||
                ownedCount >= ownedLimit) {
                appendFlags = 0x100;
            }
            x3_shopItemMarkSeen(gShopState->category, itemKey);
        }
        x3_pagedTableAppend(&gShopState->itemList, (void *)itemKey, appendFlags | 2);
    }
    x3_pagedTableSetTextBox(&gShopState->itemList, 0, 0xFD, 0x19);
    tableSetFlags(&shopState()->itemList, 0x4C);
    shopState()->itemFrame.unk12 = (shopState()->shopMode & 2) ? 0x77A8 : 0x74E8;
    shopState()->itemFrame.unk0D = (shopState()->shopMode & 2) ? ((shopState()->shopMode & 4) ? 7 : 8) : 10;
    if (restoreFlag == 0) {
        gShopState->itemList.firstVisible = savedTop;
        x3_pagedTableSeek(&gShopState->itemList, savedCursor);
        x3_pagedTableSetSlotByte(&gShopState->itemList, gShopState->itemList.cursor, 0x80);
    }
    if (gShopState->shopMode & 2) {
        x3_shopListHeadingSetup();
    }
}

/* Sets the flag bits on the key of entry index when the table has a capacity. */
static inline void tableKeySetFlag(PagedTable *table, s32 index, s32 flagBits) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags |= flagBits;
    }
}

/* Clears the flag bits on the key of entry index when the table has a capacity. */
static inline void tableKeyClearFlag(PagedTable *table, s32 index, s32 flagBits) {
    if (table->capacity != 0) {
        table->entryKeys[index].flags &= ~flagBits;
    }
}

/* Formats the list heading, greys the party members who cannot use the current item (character mask) and posts the
 * matching key guide. */
void x3_shopListHeadingSetup(void) {
    const char *headingFormat;
    s32 slotKind;
    ItemData *itemData;
    s32 i;
    s32 characterId;
    s32 hasMatch;
    s32 firstMatchIndex;
    s32 seekPending;
    s32 setupFlags;

    hasMatch = 0;
    firstMatchIndex = 0;
    seekPending = 1;
    headingFormat = x3_messageTextGet((gShopState->shopMode & 1) ? 0x79 : 0x77);
    slotKind = (s32)x3_pagedTableGetCurrentEntry(&gShopState->slotKinds);
    sprintf(gShopState->sheetText, headingFormat, x3_messageTextGet(slotKind + 0x7B));
    x3_helpLineSetText(0);
    x3_helpLineSetText(gShopState->sheetText);
    gShopState->matchCount = 0;
    itemData = x3_shopCurrentItemData();
    if (itemData == 0) {
        for (i = 0; i < gShopState->partyList.filledEntryCount; i++) {
            tableKeySetFlag(&gShopState->partyList, i, 0x100);
        }
    }

    for (i = 0; i < gShopState->partyList.filledEntryCount; i++) {
        characterId = (s32)x3_pagedTableGetEntryAt(&gShopState->partyList, i);
        tableKeySetFlag(&gShopState->partyList, i, 0x100);
        if (characterId != 0) {
            characterId = 1 << (characterId - 1);
            if (itemData != 0 && (characterId & itemData->equipment.characterMask)) {
                tableKeyClearFlag(&gShopState->partyList, i, 0x100);
                if (!hasMatch) {
                    firstMatchIndex = i;
                    hasMatch = 1;
                }
                if (i == gShopState->partyList.cursor) {
                    seekPending = 0;
                }
                gShopState->matchCount++;
            }
        }
    }
    if (hasMatch != 0 && seekPending != 0) {
        x3_pagedTableSeek(&gShopState->partyList, (u16)firstMatchIndex);
    }

    setupFlags = (gShopState->matchCount >= 2) ? 15 : 7;
    if (gShopState->category == 3 || gShopState->category == 7) {
        if (gShopState->detailState == 0) {
            gShopState->detailState = 1;
        }
        if (gShopState->detailState == 2) {
            x3_keyGuideSetStandard(setupFlags, 0);
            return;
        }
        x3_keyGuideSetStandard(setupFlags, x3_messageTextGet(0x21));
        return;
    }
    gShopState->detailState = 0;
    x3_keyGuideSetStandard(setupFlags, 0);
}

/* Returns 1 when shopMode bit 2 (the E.S. party) is set, else 0: the roster index of the party. */
static inline s32 partyRosterIndex(void) {
    if (gShopState->shopMode & 4) {
        return 1;
    }
    return 0;
}

/* Enters a shop scene: sets the fade targets to 0, refills the party list and the slot kinds when the mode works on
 * equipment or the scene is 7, then starts the scene (help text, list build and prompt). */
void x3_shopSceneEnter(s32 scene) {
    s32 i;
    s32 count;
    s32 savedCursor;
    s32 entryId;

    gShopState->scene = scene;
    x3_setSteppedTarget(&gShopState->itemFrame.fadeMenu, 0);
    x3_setSteppedTarget(&gShopState->itemFrame.fadeCards, 0);
    x3_setSteppedTarget(&gShopState->itemFrame.fadePanel, 0);
    if ((gShopState->shopMode & 2) || scene == 7) {
        count = x3_battleRosterEntryIdCountGet(partyRosterIndex());
        savedCursor = gShopState->partyList.cursor;
        x3_pagedTableSetPageSizes(&gShopState->partyList, 10, 0);
        for (i = 0; i < count; i++) {
            entryId = x3_battleRosterEntryIdGet(i, partyRosterIndex());
            if ((unsigned int)(entryId - 8) >= 5 || scene == 7) {
                x3_pagedTableAppend(&gShopState->partyList, (void *)entryId, 2);
            }
        }
        /* Called as returning nothing: with pagedTableSeek's u16 return the scene == 7 test below is
           allocated another register. */
        ((void (*)(PagedTable *, s32))x3_pagedTableSeek)(&gShopState->partyList, savedCursor);
        if (scene == 7) {
            x3_shopPartyMarkEntries();
        }
        count = partyRosterIndex() + 5;
        savedCursor = gShopState->slotKinds.cursor;
        x3_pagedTableSetPageSizes(&gShopState->slotKinds, 10, 0x188);
        for (i = 0; i < count; i++) {
            x3_pagedTableAppend(&gShopState->slotKinds, (void *)((gShopState->shopMode & 4) ? i + 5 : i), 2);
        }
        x3_pagedTableSeek(&gShopState->slotKinds, savedCursor);
    }
    switch (scene) {
    case 0:
        x3_setSteppedTarget(&gShopState->itemFrame.fadeMenu, 0x80);
        x3_helpLineSetText(x3_messageTextGet(108));
        x3_keyGuideSetStandard(7, 0);
        return;
    case 7:
        gShopState->equipPage.drawAlpha = 0;
        x3_shopEquipSetMode(2);
        return;
    case 1:
    case 2:
    case 3:
    default:
        x3_setSteppedTarget(&gShopState->itemFrame.fadePanel, 0x80);
        x3_shopListBuild(scene, 1);
        x3_shopListHeadingSetup();
        gShopState->subState = 0;
        x3_choicePromptInit(&gShopState->itemFrame.prompt, x3_messageTextGet(114), 0, 201);
        if (!(gShopState->shopMode & 2)) {
            x3_helpLineSetText(x3_messageTextGet(109));
        }
        return;
    case 4:
    case 5:
    case 6:
        x3_setSteppedTarget(&gShopState->itemFrame.fadePanel, 0x80);
        x3_shopListBuild(scene, 1);
        x3_shopListHeadingSetup();
        gShopState->subState = 0;
        x3_choicePromptInit(&gShopState->itemFrame.prompt, x3_messageTextGet(115), 0, 201);
        if (!(gShopState->shopMode & 2)) {
            x3_helpLineSetText(x3_messageTextGet(111));
        }
        break;
    }
}

typedef struct ShopScreenView {
    u8 unk000[0x340];
    PagedTable commandMenu;
    PagedTable slotKinds;
    PagedTable itemList;
    PagedTable partyList;
    u8 itemFrame[0x20];
    u8 fadeMenu[4];
    u8 fadePanel[4];
    u8 fadeCards[4];
    ChoicePrompt prompt;
    u8 unk468[0xE8];
    u8 unk550[0x298];
    u8 sheetBlock[0x1D8];
    u8 phase;
    u8 subState;
    s8 shopMode;
    u8 category;
    u8 stage;
    u8 timerMode;
    s16 timer;
    u16 level;
    u8 unk9CA;
    s8 endFlag;
    u8 resetFlag;
} ShopScreenView;

typedef struct ShopScreenRef {
    ShopScreenView *state;
} ShopScreenRef;

/* Returns gShopState viewed as the layout ShopScreenView of the update. */
static inline ShopScreenView *shopScreenView(void) {
    return ((ShopScreenRef *)&(*(ShopScreenView **)&gShopState))->state;
}

/* One frame of the shop: the top menu (scene 0), the equipment page (scene 7) or a buy and sell list with its sub
 * states (0 browsing, 1 quantity, 2 confirmation), then the fades. */
void x3_shopScreenUpdate(void) {
    s32 pendingCount = 0;
    s32 selectedKey = 0;
    s32 unitPrice = 0;
    s32 ownedBase = 0;
    ItemData *selectedItem;
    s32 subState;
    s16 oldQuantity;
    s32 command;
    s32 ownedLimit = 99;

    switch (shopScreenView()->phase) {
    case 0:
        x3_pagedTableUpdate(&shopScreenView()->commandMenu, &pendingCount);
        x3_pagedTableAnimateSlots(&shopScreenView()->commandMenu);
        if (pendingCount > 0) {
            command = (s32)x3_pagedTableGetCurrentEntry(&shopScreenView()->commandMenu);
            switch (command) {
            case 100:
            default:
                shopScreenView()->shopMode = 0;
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(1);
                break;
            case 101:
                shopScreenView()->shopMode = 2;
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(2);
                break;
            case 102:
                shopScreenView()->shopMode = 6;
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(3);
                break;
            case 103:
                shopScreenView()->shopMode = 1;
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(4);
                break;
            case 104:
                shopScreenView()->shopMode = 3;
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(5);
                break;
            case 105:
                shopScreenView()->shopMode = 7;
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(6);
                break;
            case 106:
            case 118:
                shopScreenView()->shopMode = 2;
                if (command == 118) {
                    shopScreenView()->shopMode |= 4;
                }
                x3_seVoiceStartDefault(2);
                x3_shopSceneEnter(7);
                break;
            case 107:
                x3_seVoiceStartDefault(7);
                shopScreenView()->endFlag = 1;
                break;
            }
        } else if (x3_menuPadStatusGet()->pressed & 0x40) {
            x3_seVoiceStartDefault(7);
            shopScreenView()->endFlag = 1;
        }
        break;
    case 7: x3_shopEquipUpdate(); break;
    default:
        if (shopScreenView()->itemList.filledEntryCount != 0) {
            selectedKey = (s32)x3_pagedTableGetCurrentEntry(&shopScreenView()->itemList);
            selectedItem = x3_itemDataGet(shopScreenView()->category, selectedKey);
            ownedBase = x3_itemCountGet(shopScreenView()->category, selectedKey);
            unitPrice = x3_itemPriceGet(shopScreenView()->category, selectedItem);
            ownedLimit = shopItemCountLimit(shopScreenView()->category, selectedKey);
            if (!(shopScreenView()->shopMode & 1)) {
                if (shopScreenView()->shopMode & 2) {
                    ownedBase += x3_equipItemWearerCount(shopScreenView()->category, selectedKey);
                }
            }
        }
        if (shopScreenView()->shopMode & 2) {
            x3_pagedTableAnimateSlots(&shopScreenView()->partyList);
            x3_pagedTableAnimateSlots(&shopScreenView()->slotKinds);
        }
        subState = shopScreenView()->subState;
        switch (subState) {
        case 0:
        default: {
            x3_choicePromptUpdate(&shopScreenView()->prompt, 0);
            if (x3_pagedTableUpdate(&shopScreenView()->itemList, &pendingCount) != 0) {
                if (shopScreenView()->shopMode & 2) {
                    x3_shopListHeadingSetup();
                }
            }
            x3_pagedTableAnimateSlots(&shopScreenView()->itemList);
            if (pendingCount > 0) {
                if (shopScreenView()->itemList.filledEntryCount != 0) {
                    shopScreenView()->subState = 1;
                    shopScreenView()->timer = 1;
                    shopScreenView()->stage = 0;
                    x3_helpLineSetText(x3_messageTextGet((shopScreenView()->shopMode & 1) ? 112 : 110));
                    x3_keyGuideSetStandard(7, 0);
                    x3_seVoiceStartDefault(2);
                } else {
                    x3_seVoiceStartDefault(3);
                }
            } else if (pendingCount < 0) {
                if (shopScreenView()->stage == 2) {
                    shopScreenView()->stage = 1;
                    x3_shopListHeadingSetup();
                } else {
                    x3_shopSceneEnter(0);
                }
            } else if (shopScreenView()->shopMode & 2) {
                if (x3_pagedTableUpdate(&shopScreenView()->slotKinds, &pendingCount) != 0) {
                    if (pendingCount == 0) {
                        x3_shopListBuild(shopScreenView()->phase, 0);
                        x3_shopListHeadingSetup();
                        x3_seVoiceStartDefault(1);
                    }
                }
                if (shopScreenView()->timerMode >= 2) {
                    if (x3_menuPadStatusGet()->pressed & 4) {
                        x3_pagedTableStepCursorUnmasked(&shopScreenView()->partyList, -1, 256);
                    }
                    if (x3_menuPadStatusGet()->pressed & 8) {
                        x3_pagedTableStepCursorUnmasked(&shopScreenView()->partyList, 1, 256);
                    }
                    if (x3_menuPadStatusGet()->pressed & 0xc) {
                        x3_seVoiceStartDefault(1);
                    }
                }
                if (shopScreenView()->stage == 1) {
                    if (x3_menuPadStatusGet()->pressed & 0x80) {
                        shopScreenView()->stage = 2;
                        x3_seVoiceStartDefault(6);
                        x3_shopListHeadingSetup();
                    }
                }
            }
        } break;
        case 1: {
            s32 money;
            s32 remainingSpan;
            x3_choicePromptUpdate(&shopScreenView()->prompt, 0);
            if (x3_menuPadCancelPressed()) {
                x3_shopListBuild(shopScreenView()->phase, 0);
                shopScreenView()->subState = 0;
                x3_seVoiceStartDefault(8);
                x3_shopListHeadingSetup();
                if ((shopScreenView()->shopMode & 2) == 0) {
                    x3_helpLineSetText(x3_messageTextGet((shopScreenView()->shopMode & 1) ? 111 : 109));
                } else {
                    x3_helpLineSetText(shopScreenView()->sheetBlock);
                }
            } else if (x3_menuPadConfirmPressed()) {
                shopScreenView()->subState = 2;
                x3_choicePromptInitNoText(&shopScreenView()->prompt, 0);
                x3_helpLineSetText(x3_messageTextGet(113));
                x3_seVoiceStartDefault(2);
            } else {
                oldQuantity = shopScreenView()->timer;
                if (x3_menuPadStatusGet()->repeated & 0x1000) {
                    shopScreenView()->timer += 1;
                }
                if (x3_menuPadStatusGet()->repeated & 0x4000) {
                    shopScreenView()->timer -= 1;
                }
                if (x3_menuPadStatusGet()->repeated & 0x2000) {
                    shopScreenView()->timer += 10;
                }
                if (x3_menuPadStatusGet()->repeated & 0x8000) {
                    shopScreenView()->timer -= 10;
                }
                if (shopScreenView()->timer <= 0) {
                    shopScreenView()->timer = subState;
                }
                if (shopScreenView()->shopMode & 1) {
                    if (ownedBase < shopScreenView()->timer) {
                        shopScreenView()->timer = ownedBase;
                    }
                } else {
                    remainingSpan = ownedLimit - ownedBase;
                    money = x3_itemCountGet(10, 0);
                    if (remainingSpan < shopScreenView()->timer) {
                        shopScreenView()->timer = remainingSpan;
                    }
                    if (unitPrice != 0 && money < unitPrice * shopScreenView()->timer) {
                        shopScreenView()->timer = money / unitPrice;
                    }
                }
                if (oldQuantity != shopScreenView()->timer) {
                    x3_seVoiceStartDefault(1);
                } else if (x3_menuPadStatusGet()->pressed & 0xf000) {
                    x3_seVoiceStartDefault(3);
                }
            }
        } break;
        case 2: {
            s32 money;
            s32 remainingSpan;
            if (x3_choicePromptUpdate(&shopScreenView()->prompt, 1) != 0) {
                if (shopScreenView()->prompt.state == 0) {
                    money = x3_itemCountGet(shopScreenView()->category, selectedKey);
                    if (shopScreenView()->shopMode & 1) {
                        money -= shopScreenView()->timer;
                        if (money < 0) {
                            money = 0;
                        }
                        x3_itemCountSet(shopScreenView()->category, selectedKey, money);
                        {
                            s32 price = unitPrice >> 1;

                            x3_inventoryMoneyAdd(price * shopScreenView()->timer);
                        };
                    } else {
                        money += shopScreenView()->timer;
                        if (money > ownedLimit) {
                            money = ownedLimit;
                        }
                        x3_itemCountSet(shopScreenView()->category, selectedKey, money);
                        {
                            s32 price = -unitPrice;

                            x3_inventoryMoneyAdd(price * shopScreenView()->timer);
                        };
                    }
                    x3_shopListBuild(shopScreenView()->phase, 0);
                    shopScreenView()->subState = 0;
                    x3_seVoiceStartDefault(29);
                    if ((shopScreenView()->shopMode & 2) == 0) {
                        x3_helpLineSetText(x3_messageTextGet((shopScreenView()->shopMode & 1) ? 111 : 109));
                    } else {
                        x3_helpLineSetText(shopScreenView()->sheetBlock);
                    }
                    shopScreenView()->resetFlag = 1;
                } else {
                    shopScreenView()->subState = 1;
                    x3_helpLineSetText(x3_messageTextGet((shopScreenView()->shopMode & 1) ? 112 : 110));
                    x3_seVoiceStartDefault(8);
                }
            }
        } break;
        }
        break;
    }

    x3_stepValueTowardTarget(shopScreenView()->fadeMenu);
    x3_stepValueTowardTarget(shopScreenView()->fadePanel);
    x3_stepValueTowardTarget(shopScreenView()->fadeCards);
    x3_keyGuideUpdate();
    if (shopScreenView()->level < 255) {
        shopScreenView()->level += x3_gVsyncsPerFrame << 1;
        if (shopScreenView()->level == 80) {
            x3_xglPadSetRepeat(0, 0xf000, 10, 3);
        }
    }
    if (shopScreenView()->level >= 65) {
        x3_helpLineUpdate();
    }
    if (x3_menuPadStatusGet()->pressed & 0x10) {
        x3_seVoiceStartDefault(7);
        shopScreenView()->endFlag = 1;
    }
}

s32 x3_menuPadSoftReset();

void x3_gameAbortRequest(void);

void x3_menuTransitionBegin();

void x3_menuDrawListAdd();

void x3_menuTransitionEnd();

/* Runs the shop until endFlag is set (1 closes, 2 soft reset), sends the end command and returns resetFlag (1 after a
 * purchase or a sale). */
s32 x3_shopScreenRun(void) {
    s32 commandWords[5];

    do {
        x3_shopScreenUpdate();
        if (x3_menuPadSoftReset() != 0) {
            x3_gameAbortRequest();
            ((ShopScreenView *)gShopState)->endFlag = 2;
        }
        if (((ShopScreenView *)gShopState)->endFlag != 0) {
            x3_menuTransitionBegin(((ShopScreenView *)gShopState)->endFlag == 2 ? 30 : 5);
        }
        x3_menuDrawListAdd(x3_shopScreenDraw);
        x3_menuFrameStep();
    } while (((ShopScreenView *)gShopState)->endFlag == 0);
    x3_menuTransitionEnd();
    if (((ShopScreenView *)gShopState)->endFlag == 2) {
        memset(commandWords, 0, 20);
        commandWords[4] = 128;
        x3_filterGlobalFadeAwayStart(commandWords);
    }
    return (s8)((ShopScreenView *)gShopState)->resetFlag;
}

u8 x3_gEquipKindTypes[16] = {0x04, 0x02, 0x01, 0x00};
