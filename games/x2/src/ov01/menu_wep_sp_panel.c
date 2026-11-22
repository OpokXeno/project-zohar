#include "common.h"
#include "main/xgl_font.h"
#include "main/xgl_thread.h"
#include "ov01/unit_cmd.h"
#include "ov01/calc.h"
#include "ov01/obj_slot.h"
#include "ov01/menu_panel.h"
#include "ov01/menu_tex_state.h"
#include "ov01/choice_menu.h"
#include "ov01/scene.h"
#include "ov01/gr_gp_init.h"
#include "ov01/menu_wep_sp_panel.h"
#include "ov01/battle_init.h"
#include "x2_frame.h"

#define MENU_WEPSP_ROW_STRIDE 21    /* height of one wep-special row, also the footer step */
#define MENU_TARGET_ROW_STRIDE 30   /* height of one target list row, also the cursor step */
#define MENU_PULSE_PHASE_HALF 0x80  /* the pulse folds back at half of its 0..0xFF phase */
#define MENU_PULSE_ALPHA_MIN 0x2A   /* lowest fixed alpha of the pulse */
#define MENU_STATUS_TEXT_COLOUR 0x00FFFFFC
#define MENU_HP_DISPLAY_MAX 99999             /* above this the HP is drawn as five sprites, not digits */
#define MENU_TGT_STATUS_ALPHA 0x40 /* constant of the additive blend of the target status panel's frame */

/* dataTid2WepSp: searches the 0xC-byte wepSpTbl entries for the technique id in $4. */
typedef struct WepSpEntry {
    int tid;
    int srcX; /* +0x04: the source x of the icon, the srcX argument of menuStatSpriteRGB */
    int srcY; /* +0x08: the source y of the icon, the srcY argument of menuStatSpriteRGB */
} WepSpEntry;

extern WepSpEntry x2_wepSpTbl[];

void x2_menuWepSpPanelStep(MenuState *panel);
void x2_menuWepSpPanelDraw(MenuState *panel);

extern const ColourPair x2_menuWepSpRowColors;

void x2_menuRollPercentDraw(BattleUnit *unit);

/*
 * menuTargetListNew: the same constructor as
 * menuWepSpPanelNew, with step menuTargetListStep and draw menuTargetListDraw, kept in
 * menuTargetListPanel.
 */
void x2_menuTargetListStep(MenuState *panel);
void x2_menuTargetListDraw(MenuState *panel);

/*
 * menuTgtStatusNew: constructor of the target status
 * panel kept in menuTgtStatusPanel: empty step menuTgtStatusStep, draw menuTgtStatusDraw (this file),
 * origin (348, 314), state 0 and flag 0.
 */
void x2_menuTgtStatusDraw(MenuState *panel);
void x2_menuTgtStatusStep();

WepSpEntry *x2_dataTid2WepSp(int tid) {
    int index;

    for (index = 0; x2_wepSpTbl[index].tid != 0; index++) {
        if (x2_wepSpTbl[index].tid == tid) {
            return &x2_wepSpTbl[index];
        }
    }
    return 0;
}

/*
 * menuWepSpPanelNew: allocates a menu panel with
 * objSlotAlloc, sets its step menuWepSpPanelStep and its draw menuWepSpPanelDraw,
 * origin (8, 312), state 0 and flag 0, and keeps it in menuWepSpPanel. Called from
 * the battle setup ov01StepNextEnemy.
 */
void x2_menuWepSpPanelNew(void) {
    MenuState *panel;

    panel = x2_objSlotAlloc();
    if (panel != 0) {
        panel->update = x2_menuWepSpPanelStep;
        panel->draw = x2_menuWepSpPanelDraw;
        x2_menuWepSpPanel = panel;
        x2_objStdInit(&panel->slide);
        panel->slide.position.x = 8.0f;
        panel->slide.position.y = 312.0f;
        do {
        } while (0);
        panel->flag = 0;
        panel->slide.position.z = 0;
        do {
        } while (0);
        panel->state = MENU_PANEL_STATE_IDLE;
    }
}

/*
 * menuWepSpPanelStep: the panel's step. It consumes a
 * show (1) or hide (2) request left in state by menuWepSpPanelShow/Hide and
 * sets state back to 0.
 */
void x2_menuWepSpPanelStep(MenuState *panel) {
    switch (panel->state) {
    case MENU_PANEL_STATE_IDLE: break;
    case MENU_PANEL_STATE_SHOW_REQUEST: panel->state = MENU_PANEL_STATE_IDLE; return;
    case MENU_PANEL_STATE_HIDE_REQUEST: panel->state = MENU_PANEL_STATE_IDLE; break;
    }
}

/*
 * menuPulseAlphaSet: makes the packet's blend additive, (Cs - 0) * FIX + Cd, with a constant
 * that rises and falls with the scene frame counter ov01SceneFrameCount: a triangle wave from
 * 0x2A to 0xA9.
 */
void x2_menuPulseAlphaSet(GrPacket *packet) {
    int phase;

    phase = (x2_ov01SceneFrameCount() * 2) & 0xFF;
    if (phase >= MENU_PULSE_PHASE_HALF) {
        phase = 0xFF - phase;
    }
    x2_grSetBlend(packet, 0, 2, 2, 1, phase + MENU_PULSE_ALPHA_MIN);
}

/*
 * menuWepSpPanelDraw: draws the panel while its flag
 * is set: a header, then one row per entry of the battle list from
 * dataSlotRowGet, each row's wep-special record from dataTid2WepSp, and a footer
 * at count * 21 below the rows. Calls menuRollPercentDraw for the units with keys 11 to 15.
 */
void x2_menuWepSpPanelDraw(MenuState *panel) {
    GrPacket packet;
    ColourPair rowColours = x2_menuWepSpRowColors;
    struct BattleState *battleState;
    BattleUnit *currentUnit;
    struct DataSlotRow *slotRow;
    WepSpEntry *wepSpEntry;
    int x;
    int y;
    int rowY;
    int rowIndex;
    int colourIndex;
    int rowCount;
    int shown;
    int rowStride;

    shown = panel->flag;
    if (shown != 0) {
        battleState = x2_manWorkGet();
        x = (int)panel->slide.position.x;
        y = (int)panel->slide.position.y;
        currentUnit = battleState->current;
        /* PORT: the list keeps its distance to the left edge of a wider picture, its bars start at that edge. */
        x2_frame_anchor_set(ZR_ANCHOR_LEFT);
        x2_grGpInit(&packet);
        x2_menuStepIconTexState(&packet);
        x2_grOpenSpr(&packet);
        x2_menuStatSprite2(&packet, 0, y - 10, 16, 10, 503, 214, 488, 223);
        x2_menuStatSprite(&packet, 82, y - 10, 16, 10, 488, 214);
        x2_grCloseSpr();
        x2_menuRowCursorTexState(&packet);
        slotRow = x2_dataSlotRowGet(currentUnit, x2_menuWepSpPanelCursorGet());
        x2_grOpenSpr(&packet);
        rowIndex = 0;
        if (slotRow->count > 0) {
            rowY = y;
            do {
                wepSpEntry = x2_dataTid2WepSp(slotRow->slot[rowIndex]);
                x2_menuStatSprite(&packet, 0, rowY + 10, 100, 8, 256, 214);
                colourIndex = x2_dataSlotKeyTest(currentUnit, slotRow->slot[rowIndex]) == 0;
                x2_menuStatSpriteRGB(&packet, x, rowY, 82, 17, wepSpEntry->srcX, wepSpEntry->srcY,
                                  &rowColours.colours[colourIndex]);
                rowY += MENU_WEPSP_ROW_STRIDE;
                rowIndex++;
            } while (rowIndex < slotRow->count);
        }
        x2_grCloseSpr();
        x2_menuPulseAlphaSet(&packet);
        x2_grOpenSpr(&packet);
        rowCount = x2_menuWepSpPanelRowCountGet();
        rowStride = MENU_WEPSP_ROW_STRIDE;
        x2_menuStatSprite(&packet, 0, rowCount * rowStride + y, 123, 15, 256, 198);
        x2_grCloseSpr();
        x2_grPacketSend(&packet);
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
        if (currentUnit->stats->keyUnsigned - 11U < 5U) {
            x2_menuRollPercentDraw(currentUnit);
        }
    }
}

/* menuWepSpPanelShow: requests the wep-special panel to show. */
void x2_menuWepSpPanelShow(void) {
    x2_menuWepSpPanel->state = MENU_PANEL_STATE_SHOW_REQUEST;
    x2_menuWepSpPanel->flag = 1;
}

/* menuWepSpPanelHide: requests the wep-special panel to hide. */
void x2_menuWepSpPanelHide(void) {
    x2_menuWepSpPanel->state = MENU_PANEL_STATE_HIDE_REQUEST;
    x2_menuWepSpPanel->flag = 0;
}

void x2_menuTargetListNew(void) {
    MenuState *panel;

    panel = x2_objSlotAlloc();
    if (panel != 0) {
        panel->update = x2_menuTargetListStep;
        panel->draw = x2_menuTargetListDraw;
        x2_menuTargetListPanel = panel;
        x2_objStdInit(&panel->slide);
        panel->slide.position.x = 8.0f;
        panel->slide.position.y = 312.0f;
        do {
        } while (0);
        panel->flag = 0;
        panel->slide.position.z = 0;
        do {
        } while (0);
        panel->state = MENU_PANEL_STATE_IDLE;
    }
}

/* menuTargetListStep: consumes the show or hide request, as menuWepSpPanelStep. */
void x2_menuTargetListStep(MenuState *panel) {
    switch (panel->state) {
    case MENU_PANEL_STATE_IDLE: break;
    case MENU_PANEL_STATE_SHOW_REQUEST: panel->state = MENU_PANEL_STATE_IDLE; return;
    case MENU_PANEL_STATE_HIDE_REQUEST: panel->state = MENU_PANEL_STATE_IDLE; break;
    }
}

/*
 * menuTargetListDraw: while the flag is set, draws one
 * row per key of the list from battleMaskWordsUnmatched. Each key is looked up as a
 * battle entry (battleEntryFindByKey, else battleSlotGet) and its hp and ep are printed
 * with menuNumDrawTarget and menuNumDrawTargetEp; the footer sits below the rows at the cursor.
 */
void x2_menuTargetListDraw(MenuState *panel) {
    GrPacket packet;
    int keys[8];
    int *keyPtr;
    int remaining;
    BattleUnit targetObject;
    BattleUnit *currentUnit;
    StatBlock *targetStats;
    int x;
    int y;
    int rowY;
    int keyCount;
    int i;
    int cursor;
    int hp;
    short ep;

    if (panel->flag != 0) {
        x = (int)panel->slide.position.x;
        y = (int)panel->slide.position.y;
        currentUnit = x2_manWorkGet()->current;
        keyCount = x2_battleMaskWordsUnmatched(currentUnit, keys);
        memset(&targetObject, 0, sizeof(targetObject));
        /* PORT: the list keeps its distance to the left edge of a wider picture. */
        x2_frame_anchor_set(ZR_ANCHOR_LEFT);
        x2_grGpInit(&packet);
        if (keyCount > 0) {
            remaining = keyCount;
            rowY = y;
            keyPtr = keys;
            do {
                x2_menuKeyDraw(&packet, x, rowY, *keyPtr, 1);
                x2_menuNumTexState(&packet);
                x2_grOpenSpr(&packet);
                x2_menuStatSprite(&packet, x + 32, rowY, 18, 16, 107, 0);
                x2_menuStatSprite(&packet, x + 112, rowY, 18, 16, 125, 0);
                x2_grCloseSpr();
                targetStats = x2_battleEntryFindByKey(*keyPtr);
                if (targetStats != 0) {
                    hp = targetStats->hp;
                    ep = targetStats->ep;
                } else {
                    targetStats = x2_battleSlotGet(*keyPtr);
                    hp = targetStats->hp;
                    ep = targetStats->ep;
                }
                do {
                } while (0);
                targetObject.stats = targetStats;
                keyPtr++;
                remaining--;
                x2_menuNumDrawTarget(&packet, x + 52, rowY, hp, (currentUnit->stats->keyUnsigned - 11U < 5U) ? 5 : 4, 0,
                                  &targetObject);
                x2_menuNumDrawTargetEp(&packet, x + 132, rowY, ep, 2, 0, &targetObject);
                rowY += MENU_TARGET_ROW_STRIDE;
            } while (remaining != 0);
        }
        cursor = x2_menuTargetListCursorGet();
        x2_menuRowCursorTexState(&packet);
        x2_menuPulseAlphaSet(&packet);
        x2_grOpenSpr(&packet);
        x2_menuStatSprite2(&packet, x - 2, y + cursor * MENU_TARGET_ROW_STRIDE - 2, 160, 32, 256, 198, 378, 212);
        x2_grCloseSpr();
        x2_grPacketSend(&packet);
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }
}

/* menuTargetListShow: requests the target list panel to show. */
void x2_menuTargetListShow(void) {
    x2_menuTargetListPanel->state = MENU_PANEL_STATE_SHOW_REQUEST;
    x2_menuTargetListPanel->flag = 1;
}

/* menuTargetListHide: requests the target list panel to hide. */
void x2_menuTargetListHide(void) {
    x2_menuTargetListPanel->state = MENU_PANEL_STATE_HIDE_REQUEST;
    x2_menuTargetListPanel->flag = 0;
}

void x2_menuTgtStatusNew(void) {
    MenuState *panel;

    panel = x2_objSlotAlloc();
    if (panel != 0) {
        panel->update = x2_menuTgtStatusStep;
        panel->draw = x2_menuTgtStatusDraw;
        x2_menuTgtStatusPanel = panel;
        x2_objStdInit(&panel->slide);
        panel->slide.position.x = 376.0f;
        panel->slide.position.y = 314.0f;
        panel->slide.position.z = 0;
        /* The 376 store above is overwritten: the panel starts at x 348. */
        panel->slide.position.x = 348.0f;
        panel->state = MENU_PANEL_STATE_IDLE;
        panel->flag = 0;
    }
}

/* Empty step of the target status panel; it has no body. Its global name menuTgtStatusStep is kept. */
void x2_menuTgtStatusStep(void) {}

/* Prototypes of the target status draw and its helpers. */
void x2_menuUnitStatusIconsDraw(BattleUnit *, GrPacket *, int, int);

/*
 * The 41-byte status text (strcat and xglFontPrint read it as a string): it is copied
 * as five quadwords and its terminating byte, so both views of its storage are used.
 */
union MenuStatusText {
    unsigned long long words[5];
    unsigned char text[41];
};
extern const union MenuStatusText x2_menuTgtStatusTextTemplate;
extern union MenuStatusText x2_menuTgtStatusTextBuffer;

/*
 * menuTgtStatusDraw: the draw of the target status panel
 * (menuTgtStatusPanel, set up by menuTgtStatusNew). While its flag is set it takes the
 * target from tgtUnitGet and draws the unit's values from its battle block (+0x144):
 * the value at +0x5C in five digits (sprites above 99999), the halfwords at
 * +0x92..+0x98, the flag 0x800 at +0x1C, and the status icons of
 * menuUnitStatusIconsDraw.
 */
void x2_menuTgtStatusDraw(MenuState *panel) {
    /* The packet, used through its address. */
    GrPacket packet[1];
    BattleUnit *unit;
    int x;
    int y;
    char *nameText;
    int i;

    if (panel->flag == 0) {
        return;
    }
    unit = x2_tgtUnitGet();
    if (unit == 0) {
        return;
    }
    if (unit->flags & 4) {
        return;
    }
    x = (int)panel->slide.position.x;
    y = (int)panel->slide.position.y;
    x2_menuTgtStatusTextBuffer.words[0] = x2_menuTgtStatusTextTemplate.words[0];
    x2_menuTgtStatusTextBuffer.words[1] = x2_menuTgtStatusTextTemplate.words[1];
    x2_menuTgtStatusTextBuffer.words[2] = x2_menuTgtStatusTextTemplate.words[2];
    x2_menuTgtStatusTextBuffer.words[3] = x2_menuTgtStatusTextTemplate.words[3];
    x2_menuTgtStatusTextBuffer.words[4] = x2_menuTgtStatusTextTemplate.words[4];
    x2_menuTgtStatusTextBuffer.text[40] = x2_menuTgtStatusTextTemplate.text[40];
    nameText = x2_batUnitNameGet(unit->stats->key);
    strcat(x2_menuTgtStatusTextBuffer.text, nameText);
    /* PORT: the target's panel, its name included, belongs to the event slot's group at the right edge of a wider
     * picture. */
    x2_frame_anchor_set(ZR_ANCHOR_RIGHT);
    /* PORT: the text goes through the font's queue, which keeps the logic frame's text for the draw runs between
     * two logic frames (x2_StepDrawRun): printed again there it would be drawn twice. The panel does not move. */
    if (!x2_StepDrawRun) {
        x2_xglFontPrint(x, y, MENU_STATUS_TEXT_COLOUR, x2_menuTgtStatusTextBuffer.text);
    }
    x2_grGpInit(packet);
    x2_menuHighlightTexState(packet);
    /* (Cs - 0) * FIX + Cd: the frame added to the picture. */
    x2_grSetBlend(packet, 0, 2, 2, 1, MENU_TGT_STATUS_ALPHA);
    x2_grOpenSpr(packet);
    x2_menuStatSprite2(packet, x - 2, y - 2, 160, 54, 200, 120, 255, 174);
    x2_grCloseSpr();
    y += 14;
    x2_menuUnitSlotTexState(packet);
    x2_grOpenSpr(packet);
    x2_menuStatSprite(packet, x, y, 24, 12, 146, 92);
    x2_grCloseSpr();
    if (unit->stats->hp > MENU_HP_DISPLAY_MAX) {
        x2_grOpenSpr(packet);
        for (i = 0; i < 5; i++) {
            x2_menuStatSprite(packet, x + 54 + i * 10, y - 2, 10, 14, 130, 50);
        }
        x2_grCloseSpr();
    } else {
        x2_menuNumDraw(packet, x + 54, y - 2, unit->stats->hp, 5, 2);
    }
    x2_grOpenSpr(packet);
    x2_menuStatSprite(packet, x, y + 12, 24, 12, 576, 156);
    x2_grCloseSpr();
    x2_grOpenSpr(packet);
    if (unit->stats->activeMask[0] != 0) {
        x2_menuStatSprite(packet, x + 54, y + 12, 13, 12, 576, 169);
    }
    if (unit->stats->activeMask[1] != 0) {
        x2_menuStatSprite(packet, x + 68, y + 12, 13, 12, 591, 169);
    }
    if (unit->stats->activeMask[2] != 0 || unit->stats->activeMask[3] != 0) {
        x2_menuStatSprite(packet, x + 82, y + 12, 13, 12, 606, 169);
    }
    x2_grCloseSpr();
    if (unit->stats->flags & 0x800) {
        x2_grOpenSpr(packet);
        x2_menuStatSprite(packet, x, y + 24, 18, 12, 194, 106);
        x2_grCloseSpr();
        x2_menuNumDraw(packet, x + 54, y + 24, unit->stats->counterGauge, 3, 2);
    } else {
        x2_grOpenSpr(packet);
        x2_menuStatSprite(packet, x, y + 24, 46, 12, 146, 106);
        x2_grCloseSpr();
        if (x2_calcSkillEquChkAll(16) && x2_brokenEnemyBitGet(unit->stats->key)) {
            x2_grOpenSpr(packet);
            x2_menuUnitStatusIconsDraw(unit, packet, x + 54, y + 24);
            x2_grCloseSpr();
        } else if (unit->stats->breakZones[0] != 0) {
            x2_grOpenSpr(packet);
            x2_menuStatSprite(packet, x + 54, y + 24, 10, 14, 130, 50);
            x2_grCloseSpr();
        }
    }
    x2_grPacketSend(packet);
    x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/*
 * menuUnitStatusIconsDraw: draws one icon per byte of
 * the unit body's list at +0x20, up to four bytes, stopping at a zero byte. The
 * byte picks the sprite (1, 2 or 4 give the sprite columns 0xAE, 0xBE or 0xCE),
 * and each icon is 16 units to the right of the last.
 */
void x2_menuUnitStatusIconsDraw(BattleUnit *unit, GrPacket *packet, int x, int y) {
    StatBlock *stats = unit->stats;
    int iconIndex;
    int iconSrcX;

    for (iconIndex = 0; stats->breakZones[iconIndex] != 0 && iconIndex < 4; iconIndex++) {
        switch (stats->breakZones[iconIndex]) {
        case 1: iconSrcX = 0xAE; break;
        case 2: iconSrcX = 0xBE; break;
        case 4: iconSrcX = 0xCE; break;
        default: return;
        }
        x2_menuStatSprite(packet, x, y, 16, 12, iconSrcX, 92);
        x += 16;
    }
}

/* menuTgtStatusShow: sets the visible flag (+0x94) of the target status panel. */
void x2_menuTgtStatusShow(void) {
    x2_menuTgtStatusPanel->flag = 1;
}

/* menuTgtStatusHide: clears the visible flag (+0x94) of the target status panel. */
void x2_menuTgtStatusHide(void) {
    x2_menuTgtStatusPanel->flag = 0;
}

/*
 * menuRollPercentDraw: draws a fixed panel with the unit's roll percent as a
 * three-digit number, taken from the battle block at +0x144 of the unit (its halfword
 * at +0x80). Called by menuWepSpPanelDraw for units with keys 11 to 15.
 */
void x2_menuRollPercentDraw(BattleUnit *unit) {
    /* The packet, used through its address. */
    GrPacket packet[1];

    x2_menuTexFlush();
    /* PORT: the gauge lies with the target's panel at the right edge of a wider picture. */
    x2_frame_anchor_set(ZR_ANCHOR_RIGHT);
    x2_grGpInit(packet);
    x2_menuUnitSlotTexState(packet);
    x2_grOpenSpr(packet);
    x2_menuStatSprite(packet, 0x178, 0x154, 0x12, 0xC, 0xC2, 0x6A);
    x2_grCloseSpr();
    x2_menuNumDraw(packet, 0x1AE, 0x154, unit->stats->counterGauge, 3, 2);
    x2_grPacketSend(packet);
    x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/* The panels of this file, common globals: menuTgtStatusPanel is named by deco_flags.c too. */
MenuState *x2_menuWepSpPanel;
MenuState *x2_menuTargetListPanel;
MenuState *x2_menuTgtStatusPanel;

/* Wep-special table: technique id, source x and y of its icon; a zero id ends it. */
WepSpEntry x2_wepSpTbl[10] = {{11, 256, 130}, {12, 256, 147}, {13, 256, 164}, {14, 256, 181}, {15, 338, 181},
                           {16, 338, 130}, {17, 338, 147}, {18, 338, 164}, {19, 338, 147}, {0, 0, 0}};

/* The two 4-byte row colours of menuWepSpPanelDraw. */
const ColourPair x2_menuWepSpRowColors = {{{0x80, 0x80, 0x80, 0x80}, {0x20, 0x20, 0x20, 0x80}}};

/* The status text template of menuTgtStatusDraw: 40 characters, then zero bytes up to 48. */
const union MenuStatusText x2_menuTgtStatusTextTemplate = {.text = "$han1;$prop1;$zoom15,10;$colc0c0c0;$bg3;"};

/* Name strings stored in .rodata, one array each; no reader in this file. */
const char x2_bgmFanfareName[16] = "fanfale01";
const char x2_bgmLastBossName[16] = "bosslast";
const char x2_bgmBoss02Name[8] = "boss02";
const char x2_bgmBoss01Name[8] = "boss01";
const char x2_bgmBattle02Name[16] = "battle02";
const char x2_bgmBattle01Name[16] = "battle01";
const char x2_configScriptPrefixName[8] = "cf\\sc";
