#include "common.h"
#include "main/xenoActor.h"
#include "main/debug_test.h"
#include "main/save_screen.h"
#include "main/text_marker.h"
#include "main/xgl_thread.h"
#include "main/text_window.h"
#include "main/xgl_render.h"
#include "main/xgl_camera.h"
#include "main/xgl_cd.h"
#include "main/pad.h"
#include "main/game_snap_shot.h"
#include "main/choice_menu.h"
#include "main/cursor_buffer.h"
#include "main/menu_scene.h"
#include "main/menu_draw.h"
#include "main/xgl_2.h"
#include "main/xgl_packet.h"
#include "shared.h"
#include "main/game_data.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "ov01/choice_menu.h"
#include "main/xgl_studio.h"
#include "main/xgl_cd_arena.h"
#include "main/res_get_path.h"
#include "x2_draw.h"
#include "x2_picture.h"

#include <string.h>

/* The base of the texture area in blocks (main/xgl_render.c). */
extern unsigned int x2_draw_texture_base_blocks(void);

/* Debug test menu (YosikawaTest): item count, arena size, clear colour and list layout. */
#define TEST_MENU_ITEM_COUNT 7
#define TEST_MENU_ARENA_BYTES 0x40000
#define TEST_MENU_ROW_X 40
#define TEST_MENU_ROW_Y 40
#define TEST_MENU_ROW_HEIGHT 20
#define TEST_MENU_CLEAR_R 16
#define TEST_MENU_CLEAR_G 16
#define TEST_MENU_CLEAR_B 48
#define TEST_MENU_CLEAR_A 128

/* Debug counter (debugCounterStepAndDraw): bit 0x2000 steps it up, 0x8000 steps it down, and the value is kept in 15
 * bits. */
#define DEBUG_COUNTER_UP 0x2000
#define DEBUG_COUNTER_DOWN 0x8000
#define DEBUG_COUNTER_MASK 0x7FFF

/* Choice menu test (choiceMenuTest): 19 random items in the main menu, 4 in the submenu, state machine values. */
#define CHOICE_TEST_ITEM_COUNT 19
#define CHOICE_TEST_SUB_ITEM_COUNT 4
#define CHOICE_TEST_VALUE_MASK 0x7F
enum ChoiceTestState { CHOICE_TEST_STATE_MAIN = 0, CHOICE_TEST_STATE_SUB = 1, CHOICE_TEST_STATE_DONE = -1 };

extern int x2_debugCounterValue;

static unsigned char *choiceTestItems[CHOICE_TEST_ITEM_COUNT + 1];
static unsigned char *choiceTestSubItems[6];
static u8 choiceTestFlags[24];
static short choiceTestValues[20];
/* The test menu's cursor: a ListCursor in a 0x18-byte .bss slot (the word after it is not accessed). */
typedef struct TestMenuCursor {
    ListCursor list;
    int unmodeled_14;
} TestMenuCursor;
static TestMenuCursor testMenuCursorBuffer[1];

typedef struct TestUiItemNames {
    const char *name[TEST_MENU_ITEM_COUNT];
} TestUiItemNames;

extern const char *const x2_testUiItemNames[8];
extern const char x2_testUiKanaSample[];
extern const char x2_testUiFontMarkup[];
extern const char x2_testUiTitle[];
extern char x2_testTextEntryWindowName[];
extern char x2_testTextEntryTestName[];
extern char x2_testTextEntryThanksName[];
void x2_TexturTest(void);
void x2_choiceMenuTest(void);

const char *const x2_testUiItemNames[8] = {
    x2_testUiItemNameText + 0x00, x2_testUiItemNameText + 0x10, x2_testUiItemNameText + 0x20, x2_testUiItemNameText + 0x38,
    x2_testUiItemNameText + 0x48, x2_testUiItemNameText + 0x58, x2_testUiItemNameText + 0x68, 0};

/* JP: あいうえお
 * EN: a i u e o (the first five kana) */
const char x2_testUiKanaSample[16] = "\244\242\244\244\244\246\244\250\244\252";
const char x2_testUiFontMarkup[16] = "$colc0c0c0;";
/* JP: 芳川テスト
 * EN: Yoshikawa test */
const char x2_testUiTitle[24] = "\013\313\247\300\356\245\306\245\271\245\310";

void x2_YosikawaTest(void) {
    TestUiItemNames items;
    unsigned char *entryNames[4];
    TextEntry *textEntry = 0;
    u32 i;
    ListCursor *cursor;
    AnalyzeStats block;

    items = *(TestUiItemNames *)x2_testUiItemNames;
    entryNames[0] = x2_testTextEntryWindowName;
    entryNames[1] = x2_testTextEntryTestName;
    entryNames[2] = x2_testTextEntryThanksName;
    entryNames[3] = 0;
    x2_GameResourceInit(x2_GameResourceArea(), GAME_RES_AREA_SIZE);
    x2_ov01InitAll();
    x2_xglRenderClearFrame();
    x2_XenoActorPoolInitDefault();
    x2_xglStudioMainCameraInit();
    x2_xglSleep();
    x2_ClearEnv.value.color_r = TEST_MENU_CLEAR_R;
    x2_ClearEnv.value.color_g = TEST_MENU_CLEAR_G;
    x2_ClearEnv.value.color_b = TEST_MENU_CLEAR_B;
    x2_ClearEnv.value.color_a = TEST_MENU_CLEAR_A;
    x2_xglRenderClearFrame();
    x2_cursorBufferInit(&testMenuCursorBuffer[0].list, TEST_MENU_ITEM_COUNT, 10, 0);
    x2_menuSceneReset();
    x2_xglCdArenaOpen(0, TEST_MENU_ARENA_BYTES);
    x2_textEntryPoolReset();
    x2_choiceMenuResetAll();
    x2_textWindowReset();
    x2_analyzePanelClear();

    while ((x2_PadData[0].pressed & PAD_CROSS) == 0) {
        cursor = &testMenuCursorBuffer[0].list;
        x2_cursorBufferMoveBy(cursor,
                           ((x2_PadData[0].directionRepeated >> 14) & 1) - ((x2_PadData[0].directionRepeated >> 12) & 1));
        if (x2_PadData[0].pressed & PAD_CIRCLE) {
            switch (cursor->cursor) {
            case 0:
                x2_xglCdArenaClose();
                x2_menuSceneRunLoop();
                x2_xglCdArenaOpen(0, TEST_MENU_ARENA_BYTES);
                break;
            case 1:
                x2_xglCdArenaClose();
                x2_menuSceneRunSplit();
                x2_xglCdArenaOpen(0, TEST_MENU_ARENA_BYTES);
                break;
            case 2:
                x2_xglCdArenaClose();
                if (x2_PadData[0].held & PAD_R2) {
                    x2_MenuFileMain(1);
                } else {
                    x2_MenuFileMain(0);
                }
                x2_xglCdArenaOpen(0, TEST_MENU_ARENA_BYTES);
                break;
            case 3: x2_TexturTest(); break;
            case 4:
                if (textEntry == 0) {
                    textEntry = x2_textEntryAlloc(200, 300, 200, 88, 7, entryNames);
                }
                break;
            case 5: x2_choiceMenuTest(); break;
            case 6:
                block.hp = 123456;
                block.maxHp = 123456;
                block.ep = 12;
                block.maxEp = 12;
                block.exp = 123456;
                block.skillPoints = 1234;
                block.classPoints = 1234;
                block.attackType = x2_xglSRand() & 3;
                block.attributes = x2_xglSRand();
                block.rareItem = 5;
                block.item = 8;
                block.rareItemKind = 2;
                block.itemKind = 1;
                x2_analyzePanelStart(100, 150, &block);
                break;
            }
            x2_ClearEnv.value.color_r = TEST_MENU_CLEAR_R;
            x2_ClearEnv.value.color_g = TEST_MENU_CLEAR_G;
            x2_ClearEnv.value.color_b = TEST_MENU_CLEAR_B;
            x2_ClearEnv.value.color_a = TEST_MENU_CLEAR_A;
            x2_gameWork.control &= 0xEFFFFFFF;
        }
        if (x2_PadData[0].pressed & PAD_SELECT) {
            x2_textWindowShow(32, 400, 0, x2_testUiKanaSample, 60);
        }
        if (textEntry != 0) {
            if (x2_textEntryConfirmPoll(textEntry)) {
                x2_textEntryRemove(textEntry);
                textEntry = 0;
            }
        }
        x2_textUpdate();
        x2_XenoActorDoit();
        x2_XenoActorDisp();
        x2_xglFontPrint(0, 0, 0xFFFFF0, x2_testUiFontMarkup);
        for (i = 0; i < testMenuCursorBuffer[0].list.capacity; i++) {
            x2_textDrawSegment(TEST_MENU_ROW_X, TEST_MENU_ROW_Y + i * TEST_MENU_ROW_HEIGHT, items.name[i],
                            i == testMenuCursorBuffer[0].list.cursor);
        }
        x2_xglFontDebugPrintf(0, 0, x2_testUiTitle);
        x2_xglSleep();
    }
    x2_xglCdArenaClose();
}

/* The place in blocks the test's texture set is uploaded to: the entries' places count from 0xF0000 words, 0x400
 * blocks past the base of the texture area where xglPacketTextureTrans puts a set. */
#define TEX_UPLOAD_BASE_BLOCK (0xF0000 >> 6)

/* The texture set the test uploads: its twin is tied to the buffer the file was read to (x2_picture.h), and the
 * draws below look their pictures up in it, TEX_UPLOAD_BASE_BLOCK counting as the set's base. */
static void tex_upload_emit_set(const XglTextureTransSet *list) {
    x2_picture_set_uploaded(list);
}

/* The original sent each entry of the set into texture memory here: an image transfer of width x height 32-bit pixels
 * (qwordCount quadwords at data) to block destBlock, destWidth units of 64 pixels wide. The entry's picture is part of
 * the set's twin, which tex_upload_emit_set made the last set uploaded. */
static void tex_upload_emit_image(unsigned int destBlock, int destWidth, unsigned int width, unsigned int height,
                                  const void *data, unsigned int qwordCount) {
    (void)destBlock;
    (void)destWidth;
    (void)width;
    (void)height;
    (void)data;
    (void)qwordCount;
}

void x2_xglTexUploadList(XglTextureTransSet *list) {
    XglTextureTransEntry *entry;
    int i = 0;

    tex_upload_emit_set(list);
    entry = (XglTextureTransEntry *)((u8 *)list + list->entryOffset);
    if (list->count > 0) {
        do {
            u32 header = entry->size;
            u32 low = header & 0xFFFF;
            int blocks;

            if (header == low) {
                blocks = ((int)low + 63) >> 6;
            } else {
                blocks = header >> 16;
            }
            i += 1;
            tex_upload_emit_image((u32)(entry->vramOffset + 0xF0000) >> 6, blocks, low, entry->height,
                                  (u8 *)list + entry->dataOffset, entry->dataSize);
            entry++;
        } while (i < list->count);
    }
}

/* Format of the debug counter text ("%8d"). */
extern char x2_debugCounterFormat[];

/* The counter's sprite: the 8-bit texture at block 0x3C00 (buffer width 1024 = 16 units of 64, 256 x 256 texels) over
 * the whole picture (corners in the original's drawing space, sixteenths of a pixel with the origin added). */
#define DEBUG_COUNTER_TEXTURE_BLOCK 0x3C00
#define DEBUG_COUNTER_TEXTURE_WIDTH 16
#define DEBUG_COUNTER_TEXTURE_FORMAT 0x13
#define DEBUG_COUNTER_SPRITE_X0 0x6FF8
#define DEBUG_COUNTER_SPRITE_Y0 0x71F7
#define DEBUG_COUNTER_SPRITE_X1 0x8FF8
#define DEBUG_COUNTER_SPRITE_Y1 0x8DF7
#define DEBUG_COUNTER_TEXELS 0x2000

/*
 * Shows the 8-bit texture of the test's set over the whole picture, read through the colour table at clutBlock that
 * the counter selects: one sprite, texels (0, 0) to (256, 256), colour (0x80, 0x80, 0x80, 0x80), bilinear and clamped,
 * mixed as (Cs - Cd) * FIX + Cd with FIX 0x80 (the texture replaces the picture), the depth test always passing. A
 * colour table that the set's twin does not hold draws nothing.
 */
static void debug_counter_emit_clut_sprite(unsigned int clutBlock) {
    unsigned int area = x2_draw_texture_base_blocks();
    ZrState state;
    X2DrawVertex corners[2];
    int width;
    int height;

    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
    x2_draw_blend(&state, 0, 1, 2, 1, 0x80);
    x2_draw_filter(&state, 1);
    /* The set lies at TEX_UPLOAD_BASE_BLOCK: its places count from there. */
    if (!x2_draw_texture(&state, DEBUG_COUNTER_TEXTURE_BLOCK - TEX_UPLOAD_BASE_BLOCK + area, DEBUG_COUNTER_TEXTURE_WIDTH,
                         DEBUG_COUNTER_TEXTURE_FORMAT, clutBlock - TEX_UPLOAD_BASE_BLOCK + area, 1, 0, &width,
                         &height)) {
        return;
    }
    memset(corners, 0, sizeof(corners));
    corners[0].x = X2_DRAW_X(DEBUG_COUNTER_SPRITE_X0);
    corners[0].y = X2_DRAW_Y(DEBUG_COUNTER_SPRITE_Y0);
    corners[1].x = X2_DRAW_X(DEBUG_COUNTER_SPRITE_X1);
    corners[1].y = X2_DRAW_Y(DEBUG_COUNTER_SPRITE_Y1);
    corners[1].u = DEBUG_COUNTER_TEXELS;
    corners[1].v = DEBUG_COUNTER_TEXELS;
    corners[1].rgba = 0x80808080u;
    x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, width, height);
}

void x2_debugCounterStepAndDraw(void) {
    int counter;
    unsigned int stepFlags;

    stepFlags = x2_PadData[0].repeated;
    counter = x2_debugCounterValue;
    if (stepFlags & DEBUG_COUNTER_UP) {
        x2_debugCounterValue += 1;
    }
    if (stepFlags & DEBUG_COUNTER_DOWN) {
        x2_debugCounterValue -= 1;
    }
    x2_debugCounterValue &= DEBUG_COUNTER_MASK;
    debug_counter_emit_clut_sprite(counter + 0x3C00);
    x2_xglFontDebugPrintf(16, 16, x2_debugCounterFormat, x2_debugCounterValue);
}

extern char x2_testTexturePath[];

void x2_TexturTest(void) {
    x2_xglCdReadFile(x2_testTexturePath, x2_WorkEnd, 0, CD_NOTIFY_DUMMY);
    if ((x2_PadData[0].pressed & PAD_CROSS) == 0) {
        do {
            x2_xglTexUploadList((XglTextureTransSet *)x2_WorkEnd);
            x2_debugCounterStepAndDraw();
            x2_xglSleep();
        } while ((x2_PadData[0].pressed & PAD_CROSS) == 0);
    }
}

extern unsigned char x2_choiceItemText[8];

void x2_choiceMenuTest(void) {
    int state;
    int i;
    short *pValue;
    unsigned char **pItem;
    PadRecord *pad;

    pValue = choiceTestValues;
    pItem = choiceTestItems;
    for (i = 0; i < CHOICE_TEST_ITEM_COUNT; i++) {
        *pItem++ = x2_choiceItemText;
        *pValue++ = x2_xglSRand() & CHOICE_TEST_VALUE_MASK;
        choiceTestFlags[i] = (x2_xglSRand() & 1) * 3;
    }
    choiceTestItems[CHOICE_TEST_ITEM_COUNT] = 0;
    for (i = CHOICE_TEST_SUB_ITEM_COUNT - 1; i >= 0; i--) {
        choiceTestSubItems[i] = x2_choiceItemText;
    }
    choiceTestSubItems[CHOICE_TEST_SUB_ITEM_COUNT] = 0;
    state = CHOICE_TEST_STATE_MAIN;
    x2_choiceMenuOpen(0, 30, 200, 420, 111, 1, 2, 0, choiceTestItems, choiceTestValues, choiceTestFlags);
    pad = x2_PadData;
    do {
        switch (state) {
        case CHOICE_TEST_STATE_MAIN:
            if (x2_PadData[0].directionPressed & 0x40) {
                x2_choiceMenuClose(0);
            }
            if (x2_choiceMenuIsOpen(0) == 0) {
                x2_choiceMenuGetResult(0);
                state = CHOICE_TEST_STATE_DONE;
            } else if (x2_PadData[0].pressed & PAD_TRIANGLE) {
                x2_choiceMenuSetActive(0, 0);
                x2_choiceMenuOpen(1, 30, 330, 420, 39, 1, 2, 0, choiceTestSubItems, 0, 0);
                state = CHOICE_TEST_STATE_SUB;
            }
            break;
        case CHOICE_TEST_STATE_SUB:
            if (pad->directionPressed & 0x40) {
                x2_choiceMenuClose(1);
            }
            if (x2_choiceMenuIsOpen(1) == 0) {
                if (x2_choiceMenuGetResult(1) == 0) {
                    x2_choiceMenuSetActive(0, 1);
                    state = CHOICE_TEST_STATE_MAIN;
                } else {
                    x2_choiceMenuClose(0);
                    state = CHOICE_TEST_STATE_DONE;
                }
            }
            break;
        }
        if (state == CHOICE_TEST_STATE_DONE) {
            break;
        }
        x2_textUpdate();
        x2_XenoActorDoit();
        x2_XenoActorDisp();
        x2_GameSnapShotCheck();
        x2_xglSleep();
    } while (state != CHOICE_TEST_STATE_DONE);
}

/* Clears the frame, then sleeps forever: a test loop that never returns. */
void x2_ItaiTest(void) {
    x2_xglRenderClearFrame();
    for (;;) {
        x2_xglSleep();
    }
}

/* JP: バトル●ウィン\nドウ●
 * EN: Battle win\ndow (● marks between the pieces) */
char x2_testTextEntryWindowName[24] =
    "\245\320\245\310\245\353\241\374\245\246\245\243\245\363\\n\245\311\245\246\241\374";
/* JP: テ●ス●ト●中で●
 * EN: being te●st●ed● (● marks between the pieces) */
char x2_testTextEntryTestName[24] = "\245\306\241\374\245\271\241\374\245\310\241\374\303\346\244\307\241\374";
/* JP: ございます\n●
 * EN: (polite ending; the three names read "The battle window is being tested.")\n● */
char x2_testTextEntryThanksName[16] = "\244\264\244\266\244\244\244\336\244\271\012\241\374";
char x2_testTexturePath[32] = "yosikawa\\battle01.xtx";
unsigned char x2_fontInitTagText[16] = "$init;$bg0;";
/* JP: 選択肢
 * EN: Choices */
unsigned char x2_choiceItemText[8] = "\xc1"
                                  "\xaa"
                                  "\xc2"
                                  "\xf2"
                                  "\xbb"
                                  "\xe8";
int x2_debugCounterValue = 0x80;
char x2_debugCounterFormat[16] = "%8d\000\000\000\000\000PxyHeap";
