/*
 * OV12 original TU 69: 0x00a380d8..0x00a3c6a0 (103 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_bxx.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_error.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_font.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_piclist.h"
#include "ov12/xrg_main_font.h"
#include "ov12/xrg_pad.h"
#include "ov12/xrg_paint2d.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_sound.h"
#include "ov12/xrg_v_log.h"
#include "rg_select_agws.h"
#include "x1_text.h"
#include "x1_frame.h"
#include "zohar/zr.h"

/* Values of SelDat.mode: which selector is active. */
#define SEL_MODE_CHAR 0
#define SEL_MODE_WEAPON 1
#define SEL_MODE_OFF 2

/* Values of RgSelectAGWS.state. */
enum {
    AGWS_STATE_CHAR_SELECT,
    AGWS_STATE_WEAPON_SELECT,
    AGWS_STATE_SLIDE_TO_CHAR,
    AGWS_STATE_SLIDE_TO_WEAPON,
    AGWS_STATE_START_CHAR,
    AGWS_STATE_START_WEAPON,
    AGWS_STATE_DONE,
    AGWS_STATE_CANCELLED
};

/* The picture lists slide by this many pixels, SEL_SLIDE_STEP per frame. */
#define SEL_SLIDE_WIDTH 256
#define SEL_SLIDE_STEP 32

/* Phase step and range of the bobbing of the arrows. */
#define SEL_SIN_STEP 0.3926991f
#define SEL_PI 3.1415928f
#define SEL_TWO_PI 6.2831855f
#define SEL_ARROW_BOB 4

/* Weapon list layout: visible rows, row height, origin of the list. */
#define WEP_LIST_ROWS 7
#define WEP_LIST_ROW_HEIGHT 23
#define WEP_LIST_ORIGIN_X 568
#define WEP_LIST_ORIGIN_Y 168

/* Determination window text: x of the equip type label and of the weapon
 * name, and the row height. */
#define DETERM_LABEL_X 184
#define DETERM_NAME_X 232
#define DETERM_ROW_HEIGHT 26

/* Rows of the determination window between its top and bottom edges. */
#define DETERM_WINDOW_ROWS 8

/* Bits of FloatArrow.visibility_mask: the first arrow, both arrows. */
#define FLOAT_ARROW_FIRST 1
#define FLOAT_ARROW_BOTH 3

/* Glyphs of the weapon list font; the two arrows are the characters that
 * mark more rows above and below. */
#define WEP_FONT_MORE_ABOVE '@'
#define WEP_FONT_MORE_BELOW '!'
#define WEP_FONT_GLYPH_COUNT 0x29

/*
 * Character-select cursor layout: RG_ACTOR_CHAR_NUM character positions
 * (s_aeCharTbl) plus one more, SEL_CHAR_CURSOR_NOP. That is the position
 * _CharIDToCharCursor returns for an unknown character and
 * _CharCursorToCharID maps back to RG_ACTOR_CHAR_NOP; _InitSelectChar starts
 * the cursor there and _SetSelectableSelectChar keeps it selectable
 * (SEL_CHAR_CURSOR_NOP_BIT).
 */
#define SEL_CHAR_CURSOR_NOP RG_ACTOR_CHAR_NUM
#define SEL_CHAR_CURSOR_NUM (RG_ACTOR_CHAR_NUM + 1)
#define SEL_CHAR_CURSOR_NOP_BIT (1 << SEL_CHAR_CURSOR_NOP)

/* The "no character" id (assert "eCharID != RG_ACTOR_CHAR_NOP"). */
#define RG_ACTOR_CHAR_NOP (-1)

/*
 * SelType cursor positions: 0..2 are the equip types (_EquipCurIDToEquipType),
 * SEL_TYPE_CURSOR_DETERM is the position _SetDetermModeSelType moves to and
 * _PassTimeSelType never steps onto, SEL_TYPE_CURSOR_LAST the rightmost.
 */
#define SEL_TYPE_CURSOR_DETERM 3
#define SEL_TYPE_CURSOR_LAST 4

/* _EquipCurIDToEquipType's result for a cursor that is no equip type
 * (assert "eType != RG_EQUIP_TYPE_INVALID"). */
#define RG_EQUIP_TYPE_INVALID (-1)

/* The picture indices of one character on the character-select picture list. */
typedef struct RgSelCharPicEntry {
    int m_idx[6];
} RgSelCharPicEntry;

/* The picture index of each equip type's frame on the weapon picture list. */
typedef struct SelWepPicIdx {
    int m_idx[3];
} SelWepPicIdx;

/* Messages, picture names and tables used by this TU. */
static RgFontColor s_aRed_1[2];
static RgFontColor s_aWhite_2[2];
static RgSelCharPicEntry s_ainPics_3[6];
extern const SelWepPicIdx x1_agwsSelectWepPicIndexTable;
extern const RgPicColor x1_agwsSelectConflictColor;
extern const RgPicColor x1_agwsSelectNormalColor;
extern const char x1_agwsSelectAssertCharIdNotNop[];
extern const char x1_agwsSelectAssertNameNotNil[];
extern const char x1_agwsSelectAssertNameArrayNotNil[];
extern const char x1_agwsSelectWepListTextureName[];
extern const char x1_agwsSelectAssertTextureNotNil[];
extern const char x1_agwsSelectWepListFrameTextureName[];
extern const char x1_agwsSelectUpArrowTextureName[];
extern const char x1_agwsSelectDownArrowTextureName[];
extern const char x1_agwsSelectDumpTitleFormat[];
extern const char x1_agwsSelectDumpCharacterFormat[];
extern const char x1_agwsSelectDumpWeaponNameFormat[];
extern const char x1_agwsSelectAssertResultNotNil[];
extern const char x1_agwsSelectPlayer1FrameTextureName[];
extern const char x1_agwsSelectPlayer2FrameTextureName[];
extern const char x1_agwsSelectAssertListNotNil[];
extern const char x1_agwsSelectAssertPaintNotNil[];
extern const char x1_agwsSelectUnknownSelectModeFormat[];

static void x1__InitSelect(RgSelectAGWS *pSel);
static void x1__Destruct(RgSelectAGWS *pSel);
static void x1__PassTime(RgSelectAGWS *pSel, float deltaTime);
static void x1__Disp(RgSelectAGWS *pSel);

/* Defined here: the strings of this TU; the later ones stay in place among
 * the functions and are declared after them. */
const char x1_agwsSelectAssertSelCharNotNil[16] = "pSelChar != NIL";

const char x1_agwsSelectSourcePath[24] = "../rg_select_agws.euc.c";

const char x1_agwsSelectAssertSelWepNotNil[16] = "pSelWep != NIL";

const char x1_agwsSelectAssertSizePositive[16] = "uSize > 0";

const char x1_agwsSelectAssertSizeWithinWepMax[24] = "uSize <= WEP_MAX";

const char x1_agwsSelectAssertSelWepSizePositive[24] = "pSelWep->m_uSize > 0";

const char x1_agwsSelectAssertCursorWithinSelWepSize[40] = "0 <= nCur && nCur < pSelWep->m_uSize";

const char x1_agwsSelectUnknownTypeSelectIdFormat[32] = "unknown type select ID %d";

/* Declared here, defined further down: */
extern const char x1_agwsSelectAssertSelTypeNotNil[];
extern const char x1_agwsSelectAssertEquipTypeNotInvalid[];
extern const char x1_agwsSelectAssertWepListDispNotNil[];
extern const char x1_agwsSelectAssertSelDataNotNil[];
extern const char x1_agwsSelectAssertDataNotNil[];
extern const char x1_agwsSelectAssertSelNotNil[];
extern const char x1_agwsSelectAssertInCharNotNop[];
extern const char x1_agwsSelectAssertBxxNotNil[];
extern const char x1_agwsSelectDetermFrameTopLeftTextureName[];
extern const char x1_agwsSelectDetermFrameTopRightTextureName[];
extern const char x1_agwsSelectDetermFrameBottomLeftTextureName[];
extern const char x1_agwsSelectDetermFrameBottomRightTextureName[];
extern const char x1_agwsSelectDetermFrameSideLeftTextureName[];
extern const char x1_agwsSelectDetermFrameSideRightTextureName[];
extern const char x1_agwsSelectDetermFrameInnerTextureName[];
extern const char x1_agwsSelectLeftArrowTextureName[];
extern const char x1_agwsSelectRightArrowTextureName[];
extern const char x1_agwsSelectYesTextureName[];
extern const char x1_agwsSelectNoTextureName[];
extern const char x1_agwsSelectAssertWinTopLeftNotNil[];
extern const char x1_agwsSelectAssertWinTopRightNotNil[];
extern const char x1_agwsSelectAssertWinBottomLeftNotNil[];
extern const char x1_agwsSelectAssertWinBottomRightNotNil[];
extern const char x1_agwsSelectAssertWinSideLeftNotNil[];
extern const char x1_agwsSelectAssertWinSideRightNotNil[];
extern const char x1_agwsSelectAssertWinInnerNotNil[];
extern const char x1_agwsSelectAssertWinLeftArrowNotNil[];
extern const char x1_agwsSelectAssertWinRightArrowNotNil[];
extern const char x1_agwsSelectAssertWinYesNotNil[];
extern const char x1_agwsSelectAssertWinNoNotNil[];
extern const char x1_agwsSelectAssertArrowPicLeftNotNil[];
extern const char x1_agwsSelectAssertArrowPicRightNotNil[];
extern const char x1_agwsSelectAssertViewNotNil[];
extern const char x1_agwsSelectAssertFileNameNotNil[];
extern const char x1_agwsSelectDataDirectory[];
extern const char x1_agwsSelectBxxFileName[];
extern const char x1_agwsSelectCannotLoadBxxError[];
extern const char x1_agwsSelectAgwsTopPicListFileName[];
extern const char x1_agwsSelectAgwsPicListFileName[];
extern const char x1_agwsSelectWepTopPicListFileName[];
extern const char x1_agwsSelectWepPicListFileName[];
extern const char x1_agwsSelectAssertCollectsNotNil[];

static void _disp_pic(XrgPaint2D *paint, struct RgBxxPic *pic, int x, int y) {
    x1_XrgPaint2DUseTexture(paint, pic);
    x1_XrgPaint2DAlpha(paint, XRG_PAINT2D_BLEND_LINEAR);
    x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

/* The paint tint of each player. */
static XrgPaint2DRGBA s_aPlayerCol[2] = {{51, 124, 62, 127}, {123, 90, 64, 127}};

static void _disp_pic_pl(XrgPaint2D *paint, struct RgBxxPic *pic, int x, int y, int playerIndex) {
    x1_XrgPaint2DUseTexture(paint, pic);
    x1_XrgPaint2DAlpha(paint, XRG_PAINT2D_BLEND_LINEAR);
    x1_XrgPaint2DColor(paint, &s_aPlayerCol[playerIndex]);
    x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

static RgFontGlyph s_aFontTbl_0[WEP_FONT_GLYPH_COUNT] = {
    {' ', 0, 0, 0, {0, 0}, 0, 4},       {'A', 0, 1, 1, {13, 14}, 0, -3},    {'B', 0, 15, 1, {12, 14}, 0, -3},
    {'C', 0, 28, 1, {12, 14}, 0, -3},   {'D', 0, 41, 1, {13, 14}, 0, -3},   {'E', 0, 55, 1, {12, 14}, 0, -3},
    {'F', 0, 68, 1, {11, 14}, 0, -3},   {'G', 0, 80, 1, {13, 14}, 0, -3},   {'H', 0, 94, 1, {13, 14}, 0, -3},
    {'I', 0, 108, 1, {10, 14}, 0, -3},  {'J', 0, 119, 1, {10, 14}, 0, -3},  {'K', 0, 130, 1, {13, 14}, 0, -3},
    {'L', 0, 144, 1, {11, 14}, 0, -3},  {'M', 0, 156, 1, {15, 14}, 0, -3},  {'N', 0, 172, 1, {13, 14}, 0, -3},
    {'O', 0, 186, 1, {14, 14}, 0, -3},  {'P', 0, 201, 1, {12, 14}, 0, -3},  {'Q', 0, 214, 1, {14, 14}, 0, -3},
    {'R', 0, 229, 1, {13, 14}, 0, -3},  {'S', 0, 243, 1, {12, 14}, 0, -3},  {'T', 0, 256, 1, {12, 14}, 0, -3},
    {'U', 0, 269, 1, {13, 14}, 0, -3},  {'V', 0, 283, 1, {12, 14}, 0, -3},  {'W', 0, 296, 1, {17, 14}, 0, -3},
    {'X', 0, 314, 1, {12, 14}, 0, -3},  {'Y', 0, 327, 1, {12, 14}, 0, -3},  {'Z', 0, 340, 1, {12, 14}, 0, -3},
    {'0', 0, 1, 17, {12, 14}, 0, -3},   {'1', 0, 14, 17, {12, 14}, 0, -3},  {'2', 0, 27, 17, {12, 14}, 0, -3},
    {'3', 0, 40, 17, {12, 14}, 0, -3},  {'4', 0, 53, 17, {12, 14}, 0, -3},  {'5', 0, 66, 17, {12, 14}, 0, -3},
    {'6', 0, 79, 17, {12, 14}, 0, -3},  {'7', 0, 92, 17, {12, 14}, 0, -3},  {'8', 0, 105, 17, {12, 14}, 0, -3},
    {'9', 0, 118, 17, {12, 14}, 0, -3}, {'-', 0, 131, 17, {9, 14}, 0, -3},  {'?', 0, 141, 17, {11, 14}, 0, -3},
    {'!', 0, 153, 17, {16, 14}, 0, -3}, {'@', 0, 170, 17, {16, 14}, 0, -3},
};

static RgFont *_CreateSelectWepFont(struct RgBxxPic *pic) {
    return x1_CreateRgFont(s_aFontTbl_0, WEP_FONT_GLYPH_COUNT, pic);
}

static float s_fSinRad = 0.0f;
/* The phase before the last step, for the pictures between two logic frames. */
static float s_fSinBefore = 0.0f;

static void _SinInit(void) {
    s_fSinRad = 0.0f;
    s_fSinBefore = 0.0f;
}

/* Advances the arrow bobbing phase by SEL_SIN_STEP, wrapped into -SEL_PI..SEL_PI. The phase
 * moves once per logic frame. */
static void _SinPassTime(void) {
    float phase;

    if (!x1_RgShownTick) {
        return;
    }
    s_fSinBefore = s_fSinRad;
    phase = s_fSinRad + SEL_SIN_STEP;
    while (phase > SEL_PI)
        phase -= SEL_TWO_PI;
    while (phase < -SEL_PI)
        phase += SEL_TWO_PI;
    s_fSinRad = phase;
}

static int _SinGet(int amplitude) {
    return (int)(sinf(x1_RgShownBetweenAngle(s_fSinBefore, s_fSinRad)) * (float)amplitude);
}

/* The slide of the picture lists that the picture shows: on its way from where the last logic
 * frame found it. */
static int _ShownOfsX(const RgSelectAGWS *pSel) {
    float shown;

    if ((x1_RgShownReached >= 1.0f && x1_RgShownTick) || pSel->ofsXSerial != x1_RgShownSerial) {
        return pSel->ofsX;
    }
    shown = x1_RgShownBetween((float)pSel->ofsXBefore, (float)pSel->ofsX);
    return (int)(shown < 0.0f ? shown - 0.5f : shown + 0.5f);
}

/* Returns the equip conflict result of the weapon essences, one per equip type, at slot. */
static int _CheckEquipWeps(RgWeaponEssence **essences, int slot) {
    RgEquip *equipData[RG_EQUIP_TYPE_NUM];
    unsigned int i;

    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        equipData[i] = &essences[i]->equip;
    }
    return x1_RgEquipCheckConfrict(equipData, slot);
}

/* Character id of each character-select cursor position. */
static int s_aeCharTbl[RG_ACTOR_CHAR_NUM] = {0, 4, 2, 5, 3, 1};

static int _CharCursorToCharID(int charCursor) {
    if ((unsigned int)charCursor >= RG_ACTOR_CHAR_NUM) {
        return RG_ACTOR_CHAR_NOP;
    }
    return s_aeCharTbl[charCursor];
}

static int _CharIDToCharCursor(int charID) {
    unsigned int i;

    for (i = 0; i < RG_ACTOR_CHAR_NUM; i++) {
        if (s_aeCharTbl[i] == charID) {
            return i;
        }
    }
    return SEL_CHAR_CURSOR_NOP;
}

static void _InitSelectChar(SelChar *pSelChar) {
    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0xD0);
    }
    pSelChar->x1_cursor = SEL_CHAR_CURSOR_NOP;
    pSelChar->selectableMask = SEL_CHAR_CURSOR_NOP_BIT;
}

static int _GetSelectChar(SelChar *pSelChar) {
    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0xD8);
    }
    return _CharCursorToCharID(pSelChar->x1_cursor);
}

static int _GetSelectCursor(SelChar *pSelChar) {
    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0xDE);
    }
    return pSelChar->x1_cursor;
}

static void _SetSelectableSelectChar(SelChar *pSelChar, unsigned int charIDMask) {
    unsigned int i;

    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0xE7);
    }
    pSelChar->selectableMask = 0;
    for (i = 0; i < RG_ACTOR_CHAR_NUM; i++) {
        if (charIDMask & (1 << i)) {
            pSelChar->selectableMask |= 1 << _CharIDToCharCursor(i);
        }
    }
    pSelChar->selectableMask |= SEL_CHAR_CURSOR_NOP_BIT;
    if ((pSelChar->selectableMask & (1 << pSelChar->x1_cursor)) == 0) {
        for (i = 0; i < SEL_CHAR_CURSOR_NUM; i++) {
            if (pSelChar->selectableMask & (1 << i)) {
                pSelChar->x1_cursor = i;
                break;
            }
        }
    }
}

/*
 * Moves the cursor to charID's position when that position is selectable;
 * otherwise it falls back to the highest selectable position.
 */
static void _SetCharSelectChar(SelChar *pSelChar, int charID) {
    int x1_cursor;
    unsigned int i;

    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0xFE);
    }
    if (charID == RG_ACTOR_CHAR_NOP) {
        x1_assert_prog(x1_agwsSelectAssertCharIdNotNop, x1_agwsSelectSourcePath, 0xFF);
    }
    x1_cursor = _CharIDToCharCursor(charID);
    if (pSelChar->selectableMask & (1 << x1_cursor)) {
        pSelChar->x1_cursor = x1_cursor;
        return;
    }
    for (i = 0; i < SEL_CHAR_CURSOR_NUM; i++) {
        if (pSelChar->selectableMask & (1 << i)) {
            pSelChar->x1_cursor = i;
        }
    }
}

static int _IsExistItemUpper(SelChar *pSelChar) {
    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0x10F);
    }
    return (pSelChar->selectableMask & ((1 << pSelChar->x1_cursor) - 1)) != 0;
}

static int _IsExistItemLower(SelChar *pSelChar) {
    int cursorBit;

    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0x119);
    }
    cursorBit = 1 << pSelChar->x1_cursor;
    return (pSelChar->selectableMask & ~((cursorBit - 1) | cursorBit)) != 0;
}

static int _GetSelectableSelectChar(SelChar *pSelChar) {
    int charMask;
    unsigned int charID;

    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0x126);
    }
    charMask = 0;
    for (charID = 0; charID < RG_ACTOR_CHAR_NUM; charID++) {
        if ((pSelChar->selectableMask & (1 << _CharIDToCharCursor(charID))) != 0) {
            charMask |= 1 << charID;
        }
    }
    return charMask;
}

/*
 * Moves the cursor up or down to the next selectable position and plays the
 * cursor sound when it moves.
 */
static void _PassTimeSelectChar(SelChar *pSelChar, float deltaTime) {
    int x1_cursor;
    int oldCursor;
    int step;

    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 0x133);
    }
    x1_cursor = pSelChar->x1_cursor;
    oldCursor = x1_cursor;
    if (x1_XrgPadIsUp() != 0) {
        step = -1;
    } else {
        step = x1_XrgPadIsDown() != 0;
    }
    if (step != 0) {
        do {
            x1_cursor += step;
            if ((unsigned int)x1_cursor >= SEL_CHAR_CURSOR_NUM) {
                x1_cursor = pSelChar->x1_cursor;
                break;
            }
        } while ((pSelChar->selectableMask & (1 << x1_cursor)) == 0);
    }
    pSelChar->x1_cursor = x1_cursor;
    if (x1_cursor != oldCursor) {
        x1_XrgSoundSystemCursor();
    }
}

static void _InitSelWep(SelWep *pSelWep) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x157);
    }
    pSelWep->x1_cursor = 0;
    pSelWep->m_uSize = 0;
}

/*
 * Fills the list with the weapons characterID can use for weaponType. The
 * first call passes no list and its count is checked against WEP_MAX before
 * the second fills pSelWep->list.
 */
static void _InitCharTypeSelWep(SelWep *pSelWep, int characterID, int weaponType) {
    unsigned int uSize;

    uSize = x1_RgSelectWeapons(0, characterID, weaponType);
    if (uSize == 0) {
        x1_assert_prog(x1_agwsSelectAssertSizePositive, x1_agwsSelectSourcePath, 0x160);
    }
    if (uSize > WEP_MAX) {
        x1_assert_prog(x1_agwsSelectAssertSizeWithinWepMax, x1_agwsSelectSourcePath, 0x161);
    }
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x162);
    }
    uSize = x1_RgSelectWeapons(pSelWep->list, characterID, weaponType);
    pSelWep->x1_cursor = 0;
    pSelWep->m_uSize = uSize;
}

static RgWeaponEssence *_GetEssSelWep(SelWep *pSelWep) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x16A);
    }
    if (pSelWep->m_uSize == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepSizePositive, x1_agwsSelectSourcePath, 0x16B);
    }
    return pSelWep->list[pSelWep->x1_cursor];
}

static RgWeaponEssence **_GetEssListSelWep(SelWep *pSelWep) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x172);
    }
    return pSelWep->list;
}

static unsigned int _GetEssListSizeSelWep(SelWep *pSelWep) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x179);
    }
    return pSelWep->m_uSize;
}

static int _GetCursorSelWep(SelWep *pSelWep) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x180);
    }
    return pSelWep->x1_cursor;
}

static void _SetCursorSelWep(SelWep *pSelWep, int nCur) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x187);
    }
    if (nCur < 0 || (unsigned int)nCur >= pSelWep->m_uSize) {
        x1_assert_prog(x1_agwsSelectAssertCursorWithinSelWepSize, x1_agwsSelectSourcePath, 0x188);
    }
    pSelWep->x1_cursor = nCur;
}

/*
 * Selects the first list entry whose name equals pszName and returns 1; the
 * cursor is 0 while nothing matches, and the result is 0.
 */
static int _SetCursorByNameSelWep(SelWep *pSelWep, char *pszName) {
    unsigned int i;

    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 401);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_agwsSelectAssertNameNotNil, x1_agwsSelectSourcePath, 402);
    }
    pSelWep->x1_cursor = 0;
    for (i = 0; i < pSelWep->m_uSize; i++) {
        if (strcmp(pSelWep->list[i]->databaseName, pszName) == 0) {
            pSelWep->x1_cursor = i;
            return 1;
        }
    }
    return 0;
}

static void _GetNameOnCursorSelWep(SelWep *pSelWep, char *name) {
    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x1A1);
    }
    if (pSelWep->m_uSize != 0) {
        strcpy(name, pSelWep->list[pSelWep->x1_cursor]->databaseName);
        return;
    }
    *name = '\0';
}

/*
 * deltaTime is unused here, but the caller _PassTimeSelType still passes its
 * deltaTime in $f12 to this call.
 */
static void _PassTimeSelWep(SelWep *pSelWep, float deltaTime) {
    int x1_cursor;
    int previousCursor;

    if (pSelWep == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x1AD);
    }
    if (pSelWep->m_uSize == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelWepSizePositive, x1_agwsSelectSourcePath, 0x1AE);
    }
    x1_cursor = pSelWep->x1_cursor;
    previousCursor = x1_cursor;
    if (x1_XrgPadIsUp() != 0 && x1_cursor > 0) {
        x1_cursor--;
    }
    if (x1_XrgPadIsDown() != 0 && (unsigned int)x1_cursor < pSelWep->m_uSize - 1) {
        x1_cursor++;
    }
    pSelWep->x1_cursor = x1_cursor;
    if (x1_cursor != previousCursor) {
        x1_XrgSoundSystemCursor();
    }
}

/*
 * Maps a cursor position to its equip type, or RG_EQUIP_TYPE_INVALID for a
 * position that is no type.
 */
static int _EquipCurIDToEquipType(int curID) {
    int eType;

    eType = RG_EQUIP_TYPE_INVALID;
    switch (curID) {
    case 0: eType = 0; break;
    case 1: eType = 1; break;
    case 2: eType = 2; break;
    case 3:
    case 4: break;
    default: x1_RgError(x1_agwsSelectUnknownTypeSelectIdFormat, x1_agwsSelectSourcePath, 0x1EC, curID); break;
    }
    return eType;
}

const char x1_agwsSelectAssertSelTypeNotNil[16] = "pSelType != NIL";

const char x1_agwsSelectAssertEquipTypeNotInvalid[32] = "eType != RG_EQUIP_TYPE_INVALID";

const char x1_agwsSelectAssertWepListDispNotNil[16] = "pDisp != NIL";

const char x1_agwsSelectAssertSelDataNotNil[16] = "pSelDat != NIL";

const char x1_agwsSelectAssertDataNotNil[16] = "pData != NIL";

const char x1_agwsSelectAssertSelNotNil[16] = "pSel != NIL";

const char x1_agwsSelectAssertInCharNotNop[56] = "_GetSelectChar(&pSel->m_inChar) != RG_ACTOR_CHAR_NOP";

const char x1_agwsSelectAssertBxxNotNil[16] = "pBxx != NIL";

const char x1_agwsSelectDetermFrameTopLeftTextureName[16] = "frm11on_ul.bmp";

const char x1_agwsSelectDetermFrameTopRightTextureName[16] = "frm11on_ur.bmp";

const char x1_agwsSelectDetermFrameBottomLeftTextureName[16] = "frm11on_bl.bmp";

const char x1_agwsSelectDetermFrameBottomRightTextureName[16] = "frm11on_br.bmp";

const char x1_agwsSelectDetermFrameSideLeftTextureName[16] = "frm11on_cl.bmp";

const char x1_agwsSelectDetermFrameSideRightTextureName[16] = "frm11on_cr.bmp";

const char x1_agwsSelectDetermFrameInnerTextureName[16] = "frm11on_cc.bmp";

const char x1_agwsSelectLeftArrowTextureName[24] = "icon_leftarrow.bmp";

const char x1_agwsSelectRightArrowTextureName[24] = "icon_rightarrow.bmp";

const char x1_agwsSelectYesTextureName[16] = "say_yes.bmp";

const char x1_agwsSelectNoTextureName[16] = "say_no.bmp";

const char x1_agwsSelectAssertWinTopLeftNotNil[32] = "pWinInfo->m_pTop[0] != NIL";

const char x1_agwsSelectAssertWinTopRightNotNil[32] = "pWinInfo->m_pTop[1] != NIL";

const char x1_agwsSelectAssertWinBottomLeftNotNil[32] = "pWinInfo->m_pBtm[0] != NIL";

const char x1_agwsSelectAssertWinBottomRightNotNil[32] = "pWinInfo->m_pBtm[1] != NIL";

const char x1_agwsSelectAssertWinSideLeftNotNil[32] = "pWinInfo->m_pSide[0] != NIL";

const char x1_agwsSelectAssertWinSideRightNotNil[32] = "pWinInfo->m_pSide[1] != NIL";

const char x1_agwsSelectAssertWinInnerNotNil[32] = "pWinInfo->m_pInner != NIL";

const char x1_agwsSelectAssertWinLeftArrowNotNil[32] = "pWinInfo->m_pLeft != NIL";

const char x1_agwsSelectAssertWinRightArrowNotNil[32] = "pWinInfo->m_pRight != NIL";

const char x1_agwsSelectAssertWinYesNotNil[32] = "pWinInfo->m_pMaru != NIL";

const char x1_agwsSelectAssertWinNoNotNil[32] = "pWinInfo->m_pBatu != NIL";

const char x1_agwsSelectAssertArrowPicLeftNotNil[24] = "pDat->m_apPic[0] != NIL";

const char x1_agwsSelectAssertArrowPicRightNotNil[24] = "pDat->m_apPic[1] != NIL";

static void _SetSelTypeCursor(SelType *pSelType, int mode) {
    int x1_cursor;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x1F5);
    }
    x1_cursor = pSelType->x1_cursor;
    if (x1_cursor != mode) {
        pSelType->oldCursor = x1_cursor;
        pSelType->x1_cursor = mode;
    }
}

static void _ResumeSelTypeOldCursor(SelType *pSelType) {
    pSelType->x1_cursor = pSelType->oldCursor;
}

static int _GetCursorSelType(SelType *pSelType) {
    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 517);
    }
    return pSelType->x1_cursor;
}

static int _GetTypeSelType(SelType *pSelType) {
    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 524);
    }
    return _EquipCurIDToEquipType(pSelType->x1_cursor);
}

/* Null when the cursor is not on an equip type. */
static SelWep *_GetCurSelType(SelType *pSelType) {
    int eType;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 533);
    }
    eType = _EquipCurIDToEquipType(pSelType->x1_cursor);
    if (eType == RG_EQUIP_TYPE_INVALID) {
        return 0;
    }
    return &pSelType->wepList[eType];
}

static SelWep *_GetSelWepSelType(SelType *pSelType, int equipType) {
    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 544);
    }
    return &pSelType->wepList[equipType];
}

static int _GetConfrictSelType(SelType *pSelType, int charIndex) {
    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 551);
    }
    return pSelType->confrict[charIndex];
}

static void _SetDetermModeSelType(SelType *pSelType) {
    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 558);
    }
    _SetSelTypeCursor(pSelType, SEL_TYPE_CURSOR_DETERM);
}

static void _SetSpecModeSelType(SelType *pSelType, int mode) {
    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 566);
    }
    _SetSelTypeCursor(pSelType, mode);
}

static int _GetCurrentConfrictSelType(SelType *pSelType) {
    int eType;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x23F);
    }
    eType = _EquipCurIDToEquipType(pSelType->x1_cursor);
    if (eType == RG_EQUIP_TYPE_INVALID) {
        x1_assert_prog(x1_agwsSelectAssertEquipTypeNotInvalid, x1_agwsSelectSourcePath, 0x241);
    }
    return pSelType->confrict[eType];
}

static RgWeaponEssence *_GetCurrentWeaponSelType(SelType *pSelType) {
    int eType;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x24A);
    }
    eType = _EquipCurIDToEquipType(pSelType->x1_cursor);
    if (eType == RG_EQUIP_TYPE_INVALID) {
        x1_assert_prog(x1_agwsSelectAssertEquipTypeNotInvalid, x1_agwsSelectSourcePath, 0x24C);
    }
    return _GetEssSelWep(&pSelType->wepList[eType]);
}

static void _GetAllSelType(SelType *pSelType, RgWeaponEssence **out) {
    unsigned int i;

    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        out[i] = _GetEssSelWep(&pSelType->wepList[i]);
    }
}

/* Writes the name under each equip type's cursor into aszName, WEP_NAME_SIZE bytes apiece. */
static void _GetAllNameOnCursorSelType(SelType *pSelType, char *aszName) {
    unsigned int i;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x25C);
    }
    if (aszName == 0) {
        x1_assert_prog(x1_agwsSelectAssertNameArrayNotNil, x1_agwsSelectSourcePath, 0x25D);
    }
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        _GetNameOnCursorSelWep(&pSelType->wepList[i], aszName + i * WEP_NAME_SIZE);
    }
}

/* Recomputes the conflict result of each equip type from the weapons under its cursor. */
static void _CheckConfrictSelType(SelType *pSelType) {
    RgWeaponEssence *essences[RG_EQUIP_TYPE_NUM];
    unsigned int i;

    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        essences[i] = _GetEssSelWep(&pSelType->wepList[i]);
    }
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        pSelType->confrict[i] = _CheckEquipWeps(essences, i);
    }
}

/* Moves each equip type's cursor to the weapon named in aszName, then rechecks conflicts. */
static void _SetAllCursorByNameSelType(SelType *pSelType, char *aszName) {
    unsigned int i;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x272);
    }
    if (aszName == 0) {
        x1_assert_prog(x1_agwsSelectAssertNameArrayNotNil, x1_agwsSelectSourcePath, 0x273);
    }
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        _SetCursorByNameSelWep(&pSelType->wepList[i], aszName + i * WEP_NAME_SIZE);
    }
    _CheckConfrictSelType(pSelType);
}

/* Clears the cursors, conflict results and weapon lists, and sets the character to none. */
static void _InitSelType(SelType *pSelType) {
    unsigned int i;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x283);
    }
    pSelType->x1_cursor = 0;
    pSelType->oldCursor = 0;
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        _InitSelWep(&pSelType->wepList[i]);
        pSelType->confrict[i] = 0;
    }
    pSelType->charID = RG_ACTOR_CHAR_NOP;
}

/* Resets the selector and loads the weapon list of each equip type for charID. */
static void _InitByCharSelType(SelType *pSelType, int charID) {
    unsigned int i;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x293);
    }
    _InitSelType(pSelType);
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        _InitCharTypeSelWep(&pSelType->wepList[i], charID, i);
    }
    pSelType->charID = charID;
    _CheckConfrictSelType(pSelType);
}

/*
 * Moves the equip type cursor left or right on pad input, skipping the
 * determination position.
 */
static void _PassTimeSelType(SelType *pSelType, float deltaTime) {
    int x1_cursor;
    int newCursor;
    int eType;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x2A3);
    }
    x1_cursor = pSelType->x1_cursor;
    newCursor = x1_cursor;
    eType = _EquipCurIDToEquipType(x1_cursor);
    if (eType != RG_EQUIP_TYPE_INVALID) {
        _PassTimeSelWep(&pSelType->wepList[eType], deltaTime);
    }
    if (x1_cursor != SEL_TYPE_CURSOR_DETERM) {
        if (x1_XrgPadIsLeft() != 0 && x1_cursor != 0) {
            newCursor = x1_cursor - 1;
            if (newCursor == SEL_TYPE_CURSOR_DETERM) {
                newCursor = SEL_TYPE_CURSOR_DETERM - 1;
            }
        }
        if (x1_XrgPadIsRight() != 0 && (unsigned int)newCursor < SEL_TYPE_CURSOR_LAST) {
            newCursor++;
            if (newCursor == SEL_TYPE_CURSOR_DETERM) {
                newCursor = SEL_TYPE_CURSOR_DETERM + 1;
            }
        }
    }
    _SetSelTypeCursor(pSelType, newCursor);
    if (pSelType->x1_cursor != x1_cursor) {
        x1_XrgSoundSystemCursor();
    }
    _CheckConfrictSelType(pSelType);
}

/*
 * If the current equip type conflicts, resets the cursor of each conflicting
 * list and returns 1.
 */
static int _DetachWeaponIfConfrictSelType(SelType *pSelType) {
    int eType;
    unsigned int confrict;
    int i;

    if (pSelType == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelTypeNotNil, x1_agwsSelectSourcePath, 0x2CA);
    }
    eType = _EquipCurIDToEquipType(pSelType->x1_cursor);
    if (eType != RG_EQUIP_TYPE_INVALID) {
        confrict = pSelType->confrict[eType];
        if (confrict != 0) {
            for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
                if (confrict & (1 << i)) {
                    _SetCursorSelWep(&pSelType->wepList[i], 0);
                }
            }
            _CheckConfrictSelType(pSelType);
            return 1;
        }
    }
    return 0;
}

/*
 * Sets up a weapon list display: its font, frame and arrow pictures from pBxx,
 * and its default origin.
 */
static void _InitWepListDisp(WepListDisp *pDisp, RgBxx *pBxx) {
    struct RgBxxPic *pTex;

    if (pDisp == 0) {
        x1_assert_prog(x1_agwsSelectAssertWepListDispNotNil, x1_agwsSelectSourcePath, 748);
    }
    pTex = x1_RgBxxGetPic(pBxx, x1_agwsSelectWepListTextureName);
    if (pTex == 0) {
        x1_assert_prog(x1_agwsSelectAssertTextureNotNil, x1_agwsSelectSourcePath, 751);
    }
    pDisp->font = _CreateSelectWepFont(pTex);
    pDisp->pFrame = x1_RgBxxGetPic(pBxx, x1_agwsSelectWepListFrameTextureName);
    pDisp->pUpArrow = x1_RgBxxGetPic(pBxx, x1_agwsSelectUpArrowTextureName);
    pDisp->pDownArrow = x1_RgBxxGetPic(pBxx, x1_agwsSelectDownArrowTextureName);
    pDisp->originX = WEP_LIST_ORIGIN_X;
    pDisp->originY = WEP_LIST_ORIGIN_Y;
    pDisp->topIndex = 0;
    pDisp->pSelType = 0;
    pDisp->pSelWep = 0;
}

/* Allocates a weapon list display and initializes it from pBxx. */
static WepListDisp *_CreateWepListDisp(RgBxx *pBxx) {
    WepListDisp *pDisp;

    pDisp = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(WepListDisp), x1_agwsSelectSourcePath, 767);
    _InitWepListDisp(pDisp, pBxx);
    return pDisp;
}

static void _DestructWepListDisp(WepListDisp *pDisp) {
    if (pDisp == 0) {
        x1_assert_prog(x1_agwsSelectAssertWepListDispNotNil, x1_agwsSelectSourcePath, 775);
    }
    if (pDisp->font != 0) {
        x1_DisposeRgFont(pDisp->font);
    }
}

static void _DisposeWepListDisp(WepListDisp *pDisp) {
    if (pDisp == 0) {
        x1_assert_prog(x1_agwsSelectAssertWepListDispNotNil, x1_agwsSelectSourcePath, 0x30F);
    }
    _DestructWepListDisp(pDisp);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDisp, x1_agwsSelectSourcePath, 0x311);
}

static void _SetSelectorWepListDisp(WepListDisp *pDisp, SelType *pSelType) {
    if (pDisp == 0) {
        x1_assert_prog(x1_agwsSelectAssertWepListDispNotNil, x1_agwsSelectSourcePath, 791);
    }
    pDisp->pSelType = pSelType;
    pDisp->pSelWep = 0;
    pDisp->topIndex = 0;
}

/*
 * Draws the visible rows of the selected equip type's weapon list with the
 * cursor frame, the scroll arrows and the name or conflict message of the
 * current weapon.
 */
static void _DrawWepListDisp(WepListDisp *pDisp, XrgPaint2D *paint, int ofsX, int ofsY) {
    int equipType;
    int xBase;
    int yBase;
    int x1_cursor;
    int essSize;
    RgWeaponEssence **pSlot;
    int endIdx;
    int maxTop;
    int x;
    int y;
    int i;
    int selected;
    int confrict;
    int topIndex;
    RgWeaponEssence **essList;
    unsigned int curConfrict;
    RgWeaponEssence *ess;
    SelWep *pCur;
    RgWeaponEssence *essences[RG_EQUIP_TYPE_NUM + 1];

    if (pDisp == 0) {
        x1_assert_prog(x1_agwsSelectAssertWepListDispNotNil, x1_agwsSelectSourcePath, 813);
    }
    if (pDisp->pSelType == 0) {
        return;
    }
    _GetCursorSelType(pDisp->pSelType);
    equipType = _GetTypeSelType(pDisp->pSelType);
    pCur = _GetCurSelType(pDisp->pSelType);
    if (pCur == 0) {
        return;
    }
    _GetAllSelType(pDisp->pSelType, essences);
    if (pCur != pDisp->pSelWep) {
        pDisp->pSelWep = pCur;
        pDisp->topIndex = _GetCursorSelWep(pCur) - 3;
    }
    topIndex = pDisp->topIndex;
    x1_cursor = _GetCursorSelWep(pCur);
    essSize = _GetEssListSizeSelWep(pCur);
    if (topIndex > x1_cursor - 2) {
        topIndex = x1_cursor - 2;
    }
    if (topIndex < x1_cursor - 4) {
        topIndex = x1_cursor - 4;
    }
    maxTop = essSize - WEP_LIST_ROWS;
    if (maxTop < 0) {
        maxTop = 0;
    }
    if (topIndex < 0) {
        topIndex = 0;
    } else if (topIndex > maxTop) {
        topIndex = maxTop;
    }
    pDisp->topIndex = topIndex;
    x = pDisp->originX + ofsX;
    y = pDisp->originY + ofsY;
    xBase = x;
    yBase = y;
    essList = _GetEssListSelWep(pCur);
    endIdx = topIndex + WEP_LIST_ROWS;

    for (i = topIndex; i < endIdx && i < essSize; i++) {
        selected = (i == x1_cursor);
        ess = essList[i];
        pSlot = &essences[equipType];
        *pSlot = ess;
        confrict = _CheckEquipWeps(essences, equipType);
        if (selected != 0) {
            x1_XrgPaint2DUseTexture(paint, pDisp->pFrame);
            x1_XrgPaint2DAlpha(paint, XRG_PAINT2D_BLEND_LINEAR);
            x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, x - 9, y - 8, 0, 0);
        }
        if (!confrict) {
            x1_RgFontSetColor(pDisp->font, &s_aWhite_2[selected]);
        } else {
            x1_RgFontSetColor(pDisp->font, &s_aRed_1[selected]);
        }
        x1_RgFontStr(paint, pDisp->font, ess->databaseName, x, y, 0);
        y += WEP_LIST_ROW_HEIGHT;
    }

    /*
     * Up arrow when the cursor is below the top row, down arrow when it is not
     * on the last weapon.
     */
    if (topIndex < x1_cursor) {
        x += 108;
        y = yBase - _SinGet(SEL_ARROW_BOB) + 58;
        x1_XrgPaint2DUseTexture(paint, pDisp->pUpArrow);
        x1_XrgPaint2DAlpha(paint, XRG_PAINT2D_BLEND_LINEAR);
        x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
    }
    if (x1_cursor < essSize - 1) {
        x = xBase + 108;
        y = yBase + _SinGet(SEL_ARROW_BOB) + 102;
        x1_XrgPaint2DUseTexture(paint, pDisp->pDownArrow);
        x1_XrgPaint2DAlpha(paint, XRG_PAINT2D_BLEND_LINEAR);
        x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
    }

    /* Glyphs marking more rows above and below the visible window. */
    x1_RgFontSetDefaultColor(pDisp->font);
    if (topIndex > 0) {
        x1_RgFontPut(paint, pDisp->font, WEP_FONT_MORE_ABOVE, xBase + 32, yBase - 20, 1);
    }
    if (topIndex < essSize - WEP_LIST_ROWS) {
        x1_RgFontPut(paint, pDisp->font, WEP_FONT_MORE_BELOW, xBase + 32, yBase + 156, 1);
    }

    /* Name of the current weapon, or the conflict message in its place. */
    x = xBase - 48;
    y = yBase + 192;
    ess = _GetCurrentWeaponSelType(pDisp->pSelType);
    curConfrict = _GetCurrentConfrictSelType(pDisp->pSelType);
    if (!curConfrict) {
        x1_XrgDispMainFont(x, y, ess->displayName, 0);
    } else if (curConfrict & (1 << equipType)) {
        x1_XrgDispMainFont(x, y, x1_text(X1_TEXT_OV12_AGWS_SELECT_CANNOT_EQUIP_FOR_BATTLE_TEXT), 0);
    } else {
        x1_XrgDispMainFont(x, y, x1_text(X1_TEXT_OV12_AGWS_SELECT_CANNOT_EQUIP_TOGETHER_TEXT), 0);
    }
}

/*
 * Initializes a selector to character selection, with no character and the
 * weapon lists cleared.
 */
static void _InitSelectData(SelDat *pSelDat) {
    SelChar *pSelChar;
    SelType *pSelType;

    pSelChar = &pSelDat->selChar;
    pSelType = &pSelDat->selType;
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 0x3CD);
    }
    pSelDat->mode = SEL_MODE_CHAR;
    pSelDat->playerMode = 0;
    _InitSelectChar(pSelChar);
    _InitSelType(pSelType);
    _InitByCharSelType(pSelType, _GetSelectChar(pSelChar));
    x1_InitRgSelectAGWSData(&pSelDat->base);
}

/* Logs the selected and available characters and the weapon name table of pData. */
static void _DumpSelect__(struct RgSelectAGWSData *pData, const char *pszTitle, int nValue) {
    unsigned int i;
    unsigned int j;

    x1_XrgLog(x1_agwsSelectDumpTitleFormat, x1_agwsSelectSourcePath, 0x3DD, pszTitle, nValue);
    x1_XrgLog(x1_agwsSelectDumpCharacterFormat, x1_agwsSelectSourcePath, 0x3DE, pData->selectedCharacter,
           pData->availableCharacters);
    for (i = 0; i < RG_ACTOR_CHAR_NUM; i++) {
        for (j = 0; j < RG_EQUIP_TYPE_NUM; j++) {
            x1_XrgLog(x1_agwsSelectDumpWeaponNameFormat, x1_agwsSelectSourcePath, 0x3E1, i, j, pData->weaponName[i][j]);
        }
    }
}

/* Saves the selected and the selectable characters of pSelDat into pData. */
static void _SaveCharSelectData(SelDat *pSelDat, struct RgSelectAGWSData *pData) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 0x3E9);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 0x3EA);
    }
    pData->selectedCharacter = _GetSelectChar(&pSelDat->selChar);
    pData->availableCharacters = _GetSelectableSelectChar(&pSelDat->selChar);
}

static void _SaveWepSelectData(SelDat *pSelDat, struct RgSelectAGWSData *pData) {
    SelType *pSelType;
    int charID;
    int nameIndex;

    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1012);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 1013);
    }
    charID = _GetSelectChar(&pSelDat->selChar);
    pSelType = &pSelDat->selType;
    nameIndex = charID * RG_EQUIP_TYPE_NUM;
    if ((unsigned int)charID < RG_ACTOR_CHAR_NUM) {
        /* nameIndex counts name rows: character * equip types. */
        _GetAllNameOnCursorSelType(pSelType, pData->weaponName[0][nameIndex]);
    }
}

/* Restores the selected and the selectable characters of pSelDat from pData. */
static void _LoadCharSelectData(SelDat *pSelDat, struct RgSelectAGWSData *pData) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1027);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 1028);
    }
    _SetCharSelectChar(&pSelDat->selChar, pData->selectedCharacter);
    _SetSelectableSelectChar(&pSelDat->selChar, pData->availableCharacters);
}

static void _LoadWepSelectData(SelDat *pSelDat, struct RgSelectAGWSData *pData) {
    SelType *pSelType;
    int charID;

    pSelType = &pSelDat->selType;
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 0x40E);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 0x40F);
    }
    charID = _GetSelectChar(&pSelDat->selChar);
    _InitByCharSelType(pSelType, charID);
    if ((unsigned int)charID < RG_ACTOR_CHAR_NUM) {
        _SetAllCursorByNameSelType(pSelType, pData->weaponName[charID][0]);
    }
}

static void _GetBaseSelectData(SelDat *pSelDat, struct RgSelectAGWSData *pResult) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1058);
    }
    if (pResult == 0) {
        x1_assert_prog(x1_agwsSelectAssertResultNotNil, x1_agwsSelectSourcePath, 1059);
    }
    *pResult = pSelDat->base;
}

/*
 * Loads pData into pSelDat: copies the base record, then restores the
 * character and weapon selections.
 */
static void _SetBaseSelectData(SelDat *pSelDat, struct RgSelectAGWSData *pData) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1068);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 1069);
    }
    pSelDat->base = *pData;
    _LoadCharSelectData(pSelDat, pData);
    _LoadWepSelectData(pSelDat, pData);
}

static int _GetModeSelectData(SelDat *pSelDat) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1084);
    }
    return pSelDat->mode;
}

static SelDat *_CreateSelectData(void) {
    SelDat *pSelDat;

    pSelDat = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(SelDat), x1_agwsSelectSourcePath, 1091);
    _InitSelectData(pSelDat);
    return pSelDat;
}

static void _DisposeSelectData(SelDat *pSelDat) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1099);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pSelDat, x1_agwsSelectSourcePath, 1100);
}

/* Switches from character selection to weapon selection, saving the character choice first. */
static void _TransitToWeaponSelect(SelDat *pSel) {
    struct RgSelectAGWSData *pData;

    pData = &pSel->base;
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 0x452);
    }
    if (_GetSelectChar(&pSel->selChar) == RG_ACTOR_CHAR_NOP) {
        x1_assert_prog(x1_agwsSelectAssertInCharNotNop, x1_agwsSelectSourcePath, 0x453);
    }
    pSel->mode = SEL_MODE_WEAPON;
    _SaveCharSelectData(pSel, pData);
    _LoadWepSelectData(pSel, pData);
}

/*
 * Switches from weapon selection back to character selection, saving the
 * weapon choices first.
 */
static void _TransitToCharSelect(SelDat *pSel) {
    struct RgSelectAGWSData *pData;

    pData = &pSel->base;
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 0x462);
    }
    _SaveWepSelectData(pSel, pData);
    _LoadCharSelectData(pSel, pData);
    pSel->mode = SEL_MODE_CHAR;
}

/* Writes the current weapon and character selections into the base record. */
static void _SaveToBaseData(SelDat *pSel) {
    struct RgSelectAGWSData *pData;

    pData = &pSel->base;
    _SaveWepSelectData(pSel, pData);
    _SaveCharSelectData(pSel, pData);
}

static void _TransitToOffSelect(SelDat *pSel) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 1143);
    }
    pSel->mode = SEL_MODE_OFF;
}

static void _SetPlayerModeSelectData(SelDat *pSelDat, int mode) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 1150);
    }
    pSelDat->playerMode = mode;
}

static int _GetPlayerModeSelectData(SelDat *pSel) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 1157);
    }
    return pSel->playerMode;
}

/* Passes the time to the active selector and sets the pad to the player of playerMode. */
static void _PassTimeSelectData(SelDat *pSel, float deltaTime) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 1164);
    }
    if (pSel->playerMode == 0) {
        x1_XrgPadSetID(0);
    } else {
        x1_XrgPadSetID(1);
    }
    switch (pSel->mode) {
    case SEL_MODE_WEAPON:
        _PassTimeSelType(&pSel->selType, deltaTime);
        return;
        do {
        case SEL_MODE_CHAR: _PassTimeSelectChar(&pSel->selChar, deltaTime); return;
        } while (0);
    }
}

static int _GetSelectCharID(SelDat *pSelDat) {
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 1187);
    }
    return _GetSelectChar(&pSelDat->selChar);
}

/*
 * Fills essences with the current weapon of each equip type and confricts with
 * its conflict result.
 */
static void _GetSelectWeps(SelDat *pSel, RgWeaponEssence **essences, int *confricts) {
    SelType *pSelType;
    unsigned int i;

    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 0x4AC);
    }
    pSelType = &pSel->selType;
    _GetAllSelType(pSelType, essences);
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        confricts[i] = _GetConfrictSelType(pSelType, i);
    }
}

/*
 * Stores the weapon of each equip type in apCollects, taking the first entry of
 * a list that conflicts. Returns the mask of the equip types that conflict.
 */
static int _GetWepSelection(SelDat *pSelDat, RgWeaponEssence **apCollects) {
    SelWep *pSelWep;
    RgWeaponEssence **essList;
    unsigned int i;
    int confrictMask;

    confrictMask = 0;
    for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
        pSelWep = _GetSelWepSelType(&pSelDat->selType, i);
        if (pSelWep == 0) {
            x1_assert_prog(x1_agwsSelectAssertSelWepNotNil, x1_agwsSelectSourcePath, 0x4C0);
        }
        essList = _GetEssListSelWep(pSelWep);
        if (_GetConfrictSelType(&pSelDat->selType, i) != 0) {
            confrictMask |= 1 << i;
            *apCollects = essList[0];
        } else {
            *apCollects = _GetEssSelWep(pSelWep);
        }
        apCollects++;
    }
    return confrictMask;
}

/* Draws the frame of the player selected by playerMode (0 or 1). */
static void _DrawPlayerMode(XrgPaint2D *paint, RgBxx *pBxx, int playerMode) {
    struct RgBxxPic *pic;

    pic = 0;
    if (pBxx == 0) {
        x1_assert_prog(x1_agwsSelectAssertBxxNotNil, x1_agwsSelectSourcePath, 0x4D4);
    }
    switch (playerMode) {
    case 0: pic = x1_RgBxxGetPic(pBxx, x1_agwsSelectPlayer1FrameTextureName); break;
    case 1: pic = x1_RgBxxGetPic(pBxx, x1_agwsSelectPlayer2FrameTextureName); break;
    }
    if (pic != 0) {
        _disp_pic_pl(paint, pic, 4, 0x2C, playerMode);
    }
}

/*
 * Updates the character-select picture list: the state of each character cell
 * from the selectable mask and the cursor, and the scroll arrows.
 */
static void _SetCharSelDisp(RgPicList *pList, SelChar *pSelChar, int playerMode) {
    int i;
    unsigned int x1_cursor;
    int flag;
    unsigned int selectable;
    unsigned int selChar;
    int off;
    void *pA;
    void *pB;
    RgPic *pUp;
    const char *table = (const char *)s_ainPics_3;
    RgPic *pDown;

    if (pList == 0) {
        x1_assert_prog(x1_agwsSelectAssertListNotNil, x1_agwsSelectSourcePath, 1292);
    }
    if (pSelChar == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelCharNotNil, x1_agwsSelectSourcePath, 1293);
    }
    i = 0;
    off = 0;
    selChar = _GetSelectChar(pSelChar);
    x1_cursor = _GetSelectCursor(pSelChar);
    selectable = _GetSelectableSelectChar(pSelChar);

    for (; i < RG_ACTOR_CHAR_NUM; i++, off += 24) {
        if ((unsigned int)i < RG_ACTOR_CHAR_NUM) {
            RgPic *pC;
            RgPic *pD;
            RgPic *pE;
            pA = x1_RgPicListGetPic(pList, ((const RgSelCharPicEntry *)(table + off))->m_idx[2]);
            table = pA;
            if (pA != 0) {
                table = (const char *)s_ainPics_3;
            } else if (selChar != 0) {
                table = (const char *)s_ainPics_3;
            } else {
                table = (const char *)s_ainPics_3;
            }
            pB = x1_RgPicListGetPic(pList, ((const RgSelCharPicEntry *)(off + table))->m_idx[3]);
            table = pB;
            pC = x1_RgPicListGetPic(pList, s_ainPics_3[i].m_idx[4]);
            pD = x1_RgPicListGetPic(pList, s_ainPics_3[i].m_idx[5]);
            pE = x1_RgPicListGetPic(pList, s_ainPics_3[i].m_idx[1]);
            table = (const char *)s_ainPics_3;
            if ((selectable & (1 << i)) != 0) {
                if (pA) {
                    x1_RgPicSetAlpha(pA, 3);
                    if (selChar == i) {
                        x1_RgPicNotDraw(pA, 0);
                    } else {
                        x1_RgPicNotDraw(pA, 1);
                    }
                }
                if (0 != pB) {
                    x1_RgPicSetAlpha(pB, 3);
                    x1_RgPicSetDark(pB, 1);
                    if (selChar == i) {
                        x1_RgPicNotDraw(pB, 1);
                    } else {
                        x1_RgPicNotDraw(pB, 0);
                    }
                }
                if (0 != pC) {
                    x1_RgPicNotDraw(pC, 1);
                }
                if (0 != pD) {
                    x1_RgPicNotDraw(pD, 1);
                }
                if (0 != pE) {
                    x1_RgPicNotDraw(pE, 0);
                }
            } else {
                if (pA != 0) {
                    x1_RgPicNotDraw(pA, 1);
                }
                if (pB != 0) {
                    x1_RgPicNotDraw(pB, 1);
                }
                if (pE != 0) {
                    x1_RgPicNotDraw(pE, 1);
                }
                if (pC != 0) {
                    x1_RgPicNotDraw(pC, 0);
                }
                if (pD != 0) {
                    x1_RgPicNotDraw(pD, 0);
                    x1_RgPicSetDark(pD, 1);
                }
            }
        }
    }

    /* Pictures 44 and 57 are darkened while the cursor is on a character. */
    flag = (x1_cursor != SEL_CHAR_CURSOR_NOP);
    x1_RgPicSetDark(x1_RgPicListGetPic(pList, 44), flag);
    x1_RgPicSetDark(x1_RgPicListGetPic(pList, 57), flag);

    for (i = 0; RG_ACTOR_CHAR_NUM > i; i++) {
        if ((unsigned int)i < RG_ACTOR_CHAR_NUM) {
            pA = x1_RgPicListGetPic(pList, s_ainPics_3[i].m_idx[0]);
            pB = x1_RgPicListGetPic(pList, s_ainPics_3[i].m_idx[1]);
            if (pA != 0) {
                if (selChar == i) {
                    x1_RgPicSetDark(pA, 0);
                } else {
                    x1_RgPicSetDark(pA, 1);
                }
            }
            if (pB != 0) {
                if (selChar == i) {
                    x1_RgPicSetDark(pB, 0);
                } else {
                    x1_RgPicSetDark(pB, 1);
                }
            }
        }
    }

    /* Picture 58 is drawn while an item lies above the cursor, picture 59 while one lies below; both bob vertically. */
    {
        pUp = x1_RgPicListGetPic(pList, 58);

        if (pUp != 0) {
            if (_IsExistItemUpper(pSelChar) != 0) {
                x1_RgPicNotDraw(pUp, 0);
            } else {
                x1_RgPicNotDraw(pUp, 1);
            }
            x1_RgPicSetOfsXY(pUp, 0, -_SinGet(SEL_ARROW_BOB));
        }
    }
    {
        pDown = x1_RgPicListGetPic(pList, 59);

        if (pDown != 0) {
            if (_IsExistItemLower(pSelChar) != 0) {
                x1_RgPicNotDraw(pDown, 0);
            } else {
                x1_RgPicNotDraw(pDown, 1);
            }
            x1_RgPicSetOfsXY(pDown, 0, _SinGet(SEL_ARROW_BOB));
        }
    }
}

/* Loads the pictures of the determination window into pWinInfo and checks each one. */
static void _InitDetermWin(WinInfo *pWinInfo, RgBxx *pBxx, int value0, int value1) {
    struct RgBxxPic *pBatu;

    pWinInfo->m_pTop[0] = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameTopLeftTextureName);
    pWinInfo->m_pTop[1] = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameTopRightTextureName);
    pWinInfo->m_pBtm[0] = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameBottomLeftTextureName);
    pWinInfo->m_pBtm[1] = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameBottomRightTextureName);
    pWinInfo->m_pSide[0] = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameSideLeftTextureName);
    pWinInfo->m_pSide[1] = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameSideRightTextureName);
    pWinInfo->m_pInner = x1_RgBxxGetPic(pBxx, x1_agwsSelectDetermFrameInnerTextureName);
    pWinInfo->m_pLeft = x1_RgBxxGetPic(pBxx, x1_agwsSelectLeftArrowTextureName);
    pWinInfo->m_pRight = x1_RgBxxGetPic(pBxx, x1_agwsSelectRightArrowTextureName);
    pWinInfo->m_pMaru = x1_RgBxxGetPic(pBxx, x1_agwsSelectYesTextureName);
    pBatu = x1_RgBxxGetPic(pBxx, x1_agwsSelectNoTextureName);
    pWinInfo->m_nValue0 = value0;
    pWinInfo->m_pBatu = pBatu;
    pWinInfo->m_nValue1 = value1;
    if (pWinInfo->m_pTop[0] == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinTopLeftNotNil, x1_agwsSelectSourcePath, 1434);
    }
    if (pWinInfo->m_pTop[1] == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinTopRightNotNil, x1_agwsSelectSourcePath, 1435);
    }
    if (pWinInfo->m_pBtm[0] == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinBottomLeftNotNil, x1_agwsSelectSourcePath, 1436);
    }
    if (pWinInfo->m_pBtm[1] == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinBottomRightNotNil, x1_agwsSelectSourcePath, 1437);
    }
    if (pWinInfo->m_pSide[0] == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinSideLeftNotNil, x1_agwsSelectSourcePath, 1438);
    }
    if (pWinInfo->m_pSide[1] == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinSideRightNotNil, x1_agwsSelectSourcePath, 1439);
    }
    if (pWinInfo->m_pInner == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinInnerNotNil, x1_agwsSelectSourcePath, 1440);
    }
    if (pWinInfo->m_pLeft == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinLeftArrowNotNil, x1_agwsSelectSourcePath, 1441);
    }
    if (pWinInfo->m_pRight == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinRightArrowNotNil, x1_agwsSelectSourcePath, 1442);
    }
    if (pWinInfo->m_pMaru == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinYesNotNil, x1_agwsSelectSourcePath, 1443);
    }
    if (pWinInfo->m_pBatu == 0) {
        x1_assert_prog(x1_agwsSelectAssertWinNoNotNil, x1_agwsSelectSourcePath, 1444);
    }
}

/*
 * Draws the determination window: its frame, the weapon name of each equip
 * type and the confirm and cancel texts.
 */
static void _DispDetermWindow(XrgPaint2D *paint, WinInfo *pWinInfo, SelDat *pSelDat) {
    unsigned int charID;
    int innerX;
    unsigned int i;
    unsigned int j;
    RgWeaponEssence *apCollects[RG_EQUIP_TYPE_NUM];
    struct RgBxxPic *inner;
    struct RgBxxPic *side1;
    struct RgBxxPic *side0;
    int buttonX;
    int y;
    int x;
    int baseY;
    SelDat *selData;
    int originX;
    int coord;

    coord = pWinInfo->m_nValue0;
    y = pWinInfo->m_nValue1;
    pWinInfo->m_nValue0 = coord;
    x = coord;
    _disp_pic(paint, pWinInfo->m_pTop[0], x, y);
    originX = x;
    baseY = y;
    _disp_pic(paint, pWinInfo->m_pTop[1], x + pWinInfo->m_pTop[0]->width, y);
    coord = y + pWinInfo->m_pTop[1]->height;
    y = coord;
    for (i = 0; i < DETERM_WINDOW_ROWS; i++) {
        side0 = pWinInfo->m_pSide[0];
        side1 = pWinInfo->m_pSide[1];
        inner = pWinInfo->m_pInner;
        _disp_pic(paint, side0, x, y);
        _disp_pic(paint, inner, x + side0->width, y);
        _disp_pic(paint, side1, x + side0->width + inner->width, y);
        y = y + inner->height;
    }
    _disp_pic(paint, pWinInfo->m_pBtm[0], x, y);
    x += pWinInfo->m_pBtm[0]->width;
    buttonX = originX + 281;
    _disp_pic(paint, pWinInfo->m_pBtm[1], x, y);
    y = 183;
    _disp_pic(paint, pWinInfo->m_pMaru, buttonX, baseY + 130);
    _disp_pic(paint, pWinInfo->m_pBatu, buttonX, baseY + 154);

    selData = pSelDat;
    charID = _GetWepSelection(selData, apCollects);
    _GetSelectCharID(selData);
    for (j = 0; j < RG_EQUIP_TYPE_NUM; j++) {
        switch (j) {
        case 0:
            x1_XrgDispMainFont(DETERM_LABEL_X, y, x1_text(X1_TEXT_OV12_AGWS_SELECT_DETERM_LABEL_FULL_WIDTH_L), 0);
            break;
        case 1:
            x1_XrgDispMainFont(DETERM_LABEL_X, y, x1_text(X1_TEXT_OV12_AGWS_SELECT_DETERM_LABEL_FULL_WIDTH_R), 0);
            break;
        case 2:
            x1_XrgDispMainFont(DETERM_LABEL_X, y, x1_text(X1_TEXT_OV12_AGWS_SELECT_DETERM_LABEL_FULL_WIDTH_LR), 0);
            break;
        }
        x1_XrgDispMainFont(DETERM_NAME_X, y, apCollects[j]->displayName, charID & (1u << j));
        y += DETERM_ROW_HEIGHT;
    }
    x1_XrgDispMainFont(372, y + 12, x1_text(X1_TEXT_OV12_AGWS_SELECT_DETERM_CONFIRM_TEXT), 0);
    x1_XrgDispMainFont(372, y + 36, x1_text(X1_TEXT_OV12_AGWS_SELECT_DETERM_CANCEL_TEXT), 0);
}

/* Loads the left and right arrow pictures and clears the arrow positions and visibility. */
static void _InitFloatArrowHori(FloatArrow *pDat, RgBxx *pBxx) {
    pDat->m_apPic[0] = x1_RgBxxGetPic(pBxx, x1_agwsSelectLeftArrowTextureName);
    pDat->m_apPic[1] = x1_RgBxxGetPic(pBxx, x1_agwsSelectRightArrowTextureName);
    if (pDat->m_apPic[0] == 0) {
        x1_assert_prog(x1_agwsSelectAssertArrowPicLeftNotNil, x1_agwsSelectSourcePath, 1534);
    }
    if (pDat->m_apPic[1] == 0) {
        x1_assert_prog(x1_agwsSelectAssertArrowPicRightNotNil, x1_agwsSelectSourcePath, 1535);
    }
    pDat->visibility_mask = 0;
    pDat->m_aiX[0] = 0;
    pDat->m_aiX[1] = 0;
    /*
     * gcc 2.96 -O2 reorders an unbroken run of independent stores by moving
     * the last one to the front; grouping this trailing pair in its own
     * scope keeps them in the original in-order sequence.
     */
    do {
        pDat->m_aiY[0] = 0;
        pDat->m_aiY[1] = 0;
    } while (0);
}

/* Sets the positions of both arrows from two points, each shifted by the offset. */
static void _SetFloatArrowPos(FloatArrow *arrow, int first_x, int first_y, int second_x, int second_y, int offset_x,
                              int offset_y) {
    arrow->m_aiX[0] = first_x + offset_x;
    arrow->m_aiY[0] = first_y + offset_y;
    arrow->m_aiX[1] = second_x + offset_x;
    arrow->m_aiY[1] = second_y + offset_y;
}

/* Draws each visible arrow, bobbing it horizontally by SEL_ARROW_BOB. */
static void _DispFloatArrow(XrgPaint2D *paint, FloatArrow *pDat) {
    int aOfs[2] = {-1, 1};
    unsigned int i;
    struct RgBxxPic *pic;

    for (i = 0; i < 2; i++) {
        if (pDat->visibility_mask & (1 << i)) {
            pic = pDat->m_apPic[i];
            if (pic != 0) {
                _disp_pic(paint, pic, pDat->m_aiX[i] + aOfs[i] * _SinGet(SEL_ARROW_BOB), pDat->m_aiY[i]);
            }
        }
    }
}

/*
 * Updates the weapon-select picture list while the weapon selector is active:
 * the conflict color of each equip type and the state of the cursor pictures.
 */
static void _SetWepSelPicList(RgPicList *pList, SelDat *pSelDat) {
    unsigned int slot;
    unsigned int x1_cursor;
    SelWepPicIdx picIdx;

    picIdx = x1_agwsSelectWepPicIndexTable;
    if (_GetModeSelectData(pSelDat) == SEL_MODE_WEAPON) {
        RgPic *pic;
        int equipType;
        SelType *pSelType = &pSelDat->selType;
        const RgPicColor *pConfrictColor;
        const RgPicColor *pNormalColor;

        x1_cursor = _GetCursorSelType(pSelType);
        equipType = _GetTypeSelType(pSelType);
        x1_RgPicNotDraw(x1_RgPicListGetPic(pList, 17), 1);
        x1_RgPicNotDraw(x1_RgPicListGetPic(pList, 18), 1);
        x1_RgPicNotDraw(x1_RgPicListGetPic(pList, 4), 1);
        x1_RgPicNotDraw(x1_RgPicListGetPic(pList, 3), 1);
        pConfrictColor = &x1_agwsSelectConflictColor;
        pNormalColor = &x1_agwsSelectNormalColor;

        slot = 0;
        while (RG_EQUIP_TYPE_NUM > slot) {
            RgPic *loopPic;
            RgPicColor colorA;
            RgPicColor colorB;

            colorA = *pConfrictColor;
            colorB = *pNormalColor;
            loopPic = x1_RgPicListGetPic(pList, picIdx.m_idx[slot]);
            x1_RgPicSetDark(loopPic, 1);
            if (_GetConfrictSelType(pSelType, slot) != 0) {
                x1_RgPicSetColor(loopPic, &colorA);
            } else {
                x1_RgPicSetColor(loopPic, &colorB);
            }
            slot++;
        }
        x1_RgPicSetDark(x1_RgPicListGetPic(pList, 16), 1);
        x1_RgPicSetDark(x1_RgPicListGetPic(pList, 15), 1);
        /* Picture 14 is darkened unless the cursor is before SEL_TYPE_CURSOR_DETERM. */
        pic = x1_RgPicListGetPic(pList, 14);
        x1_RgPicSetAlpha(pic, 2);
        if (x1_cursor < SEL_TYPE_CURSOR_DETERM) {
            x1_RgPicSetDark(pic, 0);
        } else {
            x1_RgPicSetDark(pic, 1);
        }
        switch (x1_cursor) {
        case RG_EQUIP_TYPE_LEFT:
        case RG_EQUIP_TYPE_RIGHT:
        case RG_EQUIP_TYPE_BACK: x1_RgPicSetDark(x1_RgPicListGetPic(pList, picIdx.m_idx[equipType]), 0); break;
        case SEL_TYPE_CURSOR_LAST:
            x1_RgPicSetDark(x1_RgPicListGetPic(pList, 16), 0);
            x1_RgPicSetDark(x1_RgPicListGetPic(pList, 15), 0);
            break;
        default: break;
        }
    }
}

/*
 * Draws the overlays of the weapon selector: the arrows beside the equip types,
 * or the determination window at its position.
 */
static void _DispWepSelOverlaps(XrgPaint2D *paint, RgBxx *pBxx, SelDat *pSelDat, int ofsX, int ofsY) {
    WinInfo win;
    FloatArrow arrow;
    int x1_cursor;

    if (paint == 0) {
        x1_assert_prog(x1_agwsSelectAssertPaintNotNil, x1_agwsSelectSourcePath, 1651);
    }
    if (pBxx == 0) {
        x1_assert_prog(x1_agwsSelectAssertBxxNotNil, x1_agwsSelectSourcePath, 1652);
    }
    if (pSelDat == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelDataNotNil, x1_agwsSelectSourcePath, 1653);
    }
    if (_GetModeSelectData(pSelDat) == SEL_MODE_WEAPON) {
        _InitFloatArrowHori(&arrow, pBxx);
        x1_cursor = _GetCursorSelType(&pSelDat->selType);
        _SetFloatArrowPos(&arrow, 256, 103, 463, 104, 256, 0);
        switch (x1_cursor) {
        case RG_EQUIP_TYPE_LEFT: arrow.visibility_mask = FLOAT_ARROW_BOTH; break;
        case RG_EQUIP_TYPE_RIGHT: arrow.visibility_mask = FLOAT_ARROW_BOTH; break;
        case RG_EQUIP_TYPE_BACK: arrow.visibility_mask = FLOAT_ARROW_BOTH; break;
        case SEL_TYPE_CURSOR_DETERM:
            _InitDetermWin(&win, pBxx, 167 - ofsX, 144 - ofsY);
            _DispDetermWindow(paint, &win, pSelDat);
            arrow.visibility_mask = 0;
            break;
        case SEL_TYPE_CURSOR_LAST:
            _SetFloatArrowPos(&arrow, 353, 411, 0, 0, -ofsX, -ofsY);
            arrow.visibility_mask = FLOAT_ARROW_FIRST;
            break;
        }
        _DispFloatArrow(paint, &arrow);
    }
}

const char x1_agwsSelectAssertViewNotNil[16] = "pView != NIL";

static void _init_camera(RgDrawView *pView) {
    if (pView == 0) {
        x1_assert_prog(x1_agwsSelectAssertViewNotNil, x1_agwsSelectSourcePath, 1751);
    }
    x1_RgDrawViewInit(pView);
}

/* Places the view at (0, 1, 4) with no rotation. */
static void _set_camera(RgDrawView *pView) {
    RgVector position;

    x1_XrgClearVector(position);
    position[1] = 1.0f;
    position[2] = 4.0f;
    x1_RgDrawViewSetPosition(pView, position);
    x1_RgDrawViewSetRotateX(pView, 0.0f);
    x1_RgDrawViewSetRotateY(pView, 0.0f);
    x1_RgDrawViewSetRotateZ(pView, 0.0f);
}

extern void x1_RgDrawFullViewShift(int pixels);

/*
 * Releases the paint, the picture lists, the selector data and the weapon list
 * display of pSel.
 */
void x1__Destruct(RgSelectAGWS *pSel) {
    x1_RgDrawFullViewShift(0);
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 0x6F0);
    }
    x1_DisposeXrgPaint2D_sub(pSel->paint, x1_agwsSelectSourcePath, 0x6F2);
    x1_DisposeRgPicList(pSel->pWepSel);
    x1_DisposeRgPicList(pSel->pWepSelTop);
    x1_DisposeRgPicList(pSel->pAgwsSel);
    x1_DisposeRgPicList(pSel->pAgwsSelTop);
    _DisposeSelectData(pSel->pSelDat);
    _DisposeWepListDisp(pSel->pWepListDisp);
    x1_DisposeRgSelectRobot(pSel->pRobot);
    x1_DisposeRgBxx_sub(pSel->pBxx, x1_agwsSelectSourcePath, 0x6FA);
}

/*
 * Advances the select screen state machine by one frame and updates the robot
 * and the selection record.
 */
static void x1__PassTime(RgSelectAGWS *pSel, float deltaTime) {
    SelDat *pSelDat;
    SelType *pSelType;
    struct RgSelectAGWSData *pData;
    struct RgSelectRobotChoice aSelection;
    unsigned int x1_cursor;
    int type;
    int charID;

    pSelDat = pSel->pSelDat;
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 1798);
    }
    if (x1_RgShownTrack) {
        pSel->ofsXBefore = pSel->ofsX;
        pSel->ofsXSerial = x1_RgShownSerial;
    }
    switch (pSel->state) {
    case AGWS_STATE_CHAR_SELECT:
        x1_RgSelectRobotScreenPos(pSel->pRobot, 0.0f);
        x1_RgSelectRobotSetMode(pSel->pRobot, -1);
        pData = &pSelDat->base;
        _SaveCharSelectData(pSelDat, pData);
        _LoadWepSelectData(pSelDat, pData);
        if (x1_XrgPadIsRight() != 0) {
            charID = _GetSelectCharID(pSelDat);
            if (charID != RG_ACTOR_CHAR_NOP) {
                pSel->state = AGWS_STATE_SLIDE_TO_WEAPON;
                _TransitToOffSelect(pSelDat);
                x1_XrgSoundSystemCursor();
                break;
            }
        }
        if (x1_XrgPadIsMaru() != 0) {
            if (_GetSelectCharID(pSelDat) == RG_ACTOR_CHAR_NOP) {
                pSel->state = AGWS_STATE_CANCELLED;
                x1_XrgSoundSystemCancel();
            } else {
                pSel->state = AGWS_STATE_SLIDE_TO_WEAPON;
                _TransitToOffSelect(pSelDat);
                x1_XrgSoundSystemOk();
            }
        }
        break;
    case AGWS_STATE_WEAPON_SELECT:
        pSelType = &pSelDat->selType;
        x1_cursor = _GetCursorSelType(pSelType);
        type = _GetTypeSelType(pSelType);
        x1_RgSelectRobotSetMode(pSel->pRobot, type);
        x1_RgSelectRobotScreenPos(pSel->pRobot, 1.0f);
        pData = &pSelDat->base;
        _SaveWepSelectData(pSelDat, pData);
        if (x1_XrgPadIsLR() != 0) {
            if (x1_cursor != SEL_TYPE_CURSOR_DETERM) {
                _SetSpecModeSelType(pSelType, RG_EQUIP_TYPE_BACK);
                x1_XrgSoundSystemCursor();
            }
        } else if (x1_XrgPadIsL12() != 0) {
            if (x1_cursor != SEL_TYPE_CURSOR_DETERM) {
                _SetSpecModeSelType(pSelType, RG_EQUIP_TYPE_LEFT);
                x1_XrgSoundSystemCursor();
            }
        } else if (x1_XrgPadIsR12() != 0) {
            if (x1_cursor != SEL_TYPE_CURSOR_DETERM) {
                _SetSpecModeSelType(pSelType, RG_EQUIP_TYPE_RIGHT);
                x1_XrgSoundSystemCursor();
            }
        } else if (x1_XrgPadIsLeft() != 0) {
            if (x1_cursor == RG_EQUIP_TYPE_LEFT) {
                pSel->state = AGWS_STATE_SLIDE_TO_CHAR;
                _TransitToOffSelect(pSelDat);
                x1_XrgSoundSystemCursor();
            }
        } else if (x1_XrgPadIsMaru() != 0) {
            switch (x1_cursor) {
            case RG_EQUIP_TYPE_LEFT:
            case RG_EQUIP_TYPE_RIGHT:
            case RG_EQUIP_TYPE_BACK:
                if (_DetachWeaponIfConfrictSelType(pSelType) == 0) {
                    _SetDetermModeSelType(pSelType);
                    x1_XrgSoundSystemOk();
                } else {
                    x1_XrgSoundSystemNG();
                }
                break;
            case SEL_TYPE_CURSOR_DETERM:
                pSel->state = AGWS_STATE_DONE;
                x1_XrgSoundSystemOk();
                break;
            case SEL_TYPE_CURSOR_LAST:
                pSel->state = AGWS_STATE_SLIDE_TO_CHAR;
                _TransitToOffSelect(pSelDat);
                x1_XrgSoundSystemCancel();
                break;
            }
        } else if (x1_XrgPadIsBatu() != 0) {
            if (x1_cursor != SEL_TYPE_CURSOR_DETERM) {
                pSel->state = AGWS_STATE_SLIDE_TO_CHAR;
                _TransitToOffSelect(pSelDat);
                x1_XrgSoundSystemCancel();
            } else {
                _ResumeSelTypeOldCursor(pSelType);
                x1_XrgSoundSystemCancel();
            }
        }
        break;
    /* Slides the picture lists back to the character side, then starts character selection. */
    case AGWS_STATE_SLIDE_TO_CHAR:
        if (pSel->ofsX < 0) {
            pSel->ofsX += SEL_SLIDE_STEP;
            if (pSel->ofsX > 0) {
                pSel->ofsX = 0;
            }
            if (pSel->ofsX >= 0) {
                pSel->state = AGWS_STATE_START_CHAR;
            }
        } else {
            pSel->state = AGWS_STATE_START_CHAR;
        }
        x1_RgSelectRobotScreenPos(pSel->pRobot, (float)-pSel->ofsX * (1.0f / SEL_SLIDE_WIDTH));
        break;
    /* Slides the picture lists to the weapon side, then starts weapon selection. */
    case AGWS_STATE_SLIDE_TO_WEAPON:
        if (pSel->ofsX < -(SEL_SLIDE_WIDTH - 1)) {
            pSel->state = AGWS_STATE_START_WEAPON;
        } else {
            pSel->ofsX -= SEL_SLIDE_STEP;
            if (pSel->ofsX < -SEL_SLIDE_WIDTH) {
                pSel->ofsX = -SEL_SLIDE_WIDTH;
            }
            if (pSel->ofsX < -(SEL_SLIDE_WIDTH - 1)) {
                pSel->state = AGWS_STATE_START_WEAPON;
            }
        }
        _TransitToWeaponSelect(pSelDat);
        x1_RgSelectRobotScreenPos(pSel->pRobot, (float)-pSel->ofsX * (1.0f / SEL_SLIDE_WIDTH));
        break;
    case AGWS_STATE_START_CHAR:
        pSel->state = AGWS_STATE_CHAR_SELECT;
        x1_RgPicListSetDrawEnable(pSel->pAgwsSelTop, 1);
        x1_RgPicListSetDrawEnable(pSel->pWepSelTop, 0);
        _TransitToCharSelect(pSelDat);
        break;
    case AGWS_STATE_START_WEAPON:
        pSel->state = AGWS_STATE_WEAPON_SELECT;
        x1_RgPicListSetDrawEnable(pSel->pAgwsSelTop, 0);
        x1_RgPicListSetDrawEnable(pSel->pWepSelTop, 1);
        _SetSelectorWepListDisp(pSel->pWepListDisp, &pSelDat->selType);
        break;
    case AGWS_STATE_DONE:
    case AGWS_STATE_CANCELLED: break;
    default: x1_RgError(x1_agwsSelectUnknownSelectModeFormat, x1_agwsSelectSourcePath, 1987, pSel->state); break;
    }
    /*
     * Applies this frame's pad input to the selectors, then sends the
     * selection to the robot.
     */
    _PassTimeSelectData(pSelDat, deltaTime);
    x1_RgSelectRobotPassTime(pSel->pRobot, deltaTime);
    aSelection.actorID = _GetSelectCharID(pSelDat);
    _GetSelectWeps(pSelDat, aSelection.weapons, aSelection.weaponActive);
    x1_RgSelectRobotSet(pSel->pRobot, &aSelection);
}

const char x1_agwsSelectAssertFileNameNotNil[24] = "pszFileName != NIL";

const char x1_agwsSelectDataDirectory[16] = "data\\nisimori\\";

const char x1_agwsSelectBxxFileName[16] = "select.bxx";

const char x1_agwsSelectCannotLoadBxxError[24] = "cannot load select.bxx";

const char x1_agwsSelectAgwsTopPicListFileName[16] = "agwsseltop.r2d";

const char x1_agwsSelectAgwsPicListFileName[16] = "agwssel.r2d";

const char x1_agwsSelectWepTopPicListFileName[16] = "wepseltop.r2d";

const char x1_agwsSelectWepPicListFileName[16] = "wepsel.r2d";

const char x1_agwsSelectAssertCollectsNotNil[24] = "apCollects != NIL";

/*
 * Draws the select screen: the robot, the character and weapon picture lists,
 * the weapon list and the overlays.
 */
void x1__Disp(RgSelectAGWS *pSel) {
    SelDat *pSelDat;
    int ofsX;

    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 0x7DA);
    }
    pSelDat = pSel->pSelDat;
    ofsX = _ShownOfsX(pSel);
    _SinPassTime();
    /* The robot stands in the frame of the character side, which lies against the left edge. */
    x1_RgDrawFullViewShift(x1_frame_anchor_shift(ZR_ANCHOR_CENTRE) - x1_frame_anchor_shift(ZR_ANCHOR_LEFT));
    x1_RgSelectRobotDisp(pSel->pRobot);
    /* The character side lies on the left half of the picture and slides out to the left edge, the weapon
     * side on the right half and slides in from the right edge, so each keeps its anchor and its hidden
     * place stays off the wide picture. The robot between them is a 3D view and keeps its place. */
    x1_frame_anchor_set(ZR_ANCHOR_LEFT);
    _DrawPlayerMode(pSel->paint, pSel->pBxx, _GetPlayerModeSelectData(pSelDat));
    _SetCharSelDisp(pSel->pAgwsSel, &pSelDat->selChar, _GetPlayerModeSelectData(pSelDat));
    _SetWepSelPicList(pSel->pWepSel, pSelDat);
    x1_frame_anchor_set(ZR_ANCHOR_RIGHT);
    _DrawWepListDisp(pSel->pWepListDisp, pSel->paint, ofsX, pSel->ofsY);
    x1_RgPicSetAlpha(x1_RgPicListGetPic(pSel->pAgwsSelTop, 0), 3);
    x1_RgPicSetAlpha(x1_RgPicListGetPic(pSel->pWepSelTop, 0x19), 3);
    x1_frame_anchor_set(ZR_ANCHOR_LEFT);
    x1_RgPicListDraw(pSel->pAgwsSelTop, pSel->paint);
    x1_frame_anchor_set(ZR_ANCHOR_RIGHT);
    x1_RgPicListDraw(pSel->pWepSelTop, pSel->paint);
    x1_RgPicListSetOffset(pSel->pAgwsSel, ofsX, pSel->ofsY);
    x1_RgPicListSetOffset(pSel->pWepSel, ofsX, pSel->ofsY);
    x1_frame_anchor_set(ZR_ANCHOR_LEFT);
    x1_RgPicListDraw(pSel->pAgwsSel, pSel->paint);
    x1_frame_anchor_set(ZR_ANCHOR_RIGHT);
    x1_RgPicListDraw(pSel->pWepSel, pSel->paint);
    _DispWepSelOverlaps(pSel->paint, pSel->pBxx, pSelDat, ofsX, pSel->ofsY);
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x1_XrgPaint2DFlush(pSel->paint);
}

/* Loads the picture list stored in the data file pszFileName, with the textures of pBxx. */
static struct RgPicList *_LoadPicList(const char *pszFileName, struct RgBxx *pBxx) {
    RgFileSysData *pFile;
    struct RgPicList *pList;

    if (pBxx == 0) {
        x1_assert_prog(x1_agwsSelectAssertBxxNotNil, x1_agwsSelectSourcePath, 2052);
    }
    if (pszFileName == 0) {
        x1_assert_prog(x1_agwsSelectAssertFileNameNotNil, x1_agwsSelectSourcePath, 2053);
    }
    pFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), pszFileName, x1_agwsSelectDataDirectory);
    if (pFile == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 2056);
    }
    pList = x1_CreateRgPicListFromBinary(pBxx, pFile->data);
    x1_DisposeRgFileSysData_sub(pFile, x1_agwsSelectSourcePath, 2058);
    return pList;
}

/*
 * Creates the select screen: its data, camera, BXX resource, picture lists,
 * weapon list, paint object and robot.
 */
void x1__InitSelect(RgSelectAGWS *pSel) {
    RgBxx *pBxx;
    RgDrawStudio *pStudio;

    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 0x810);
    }
    pSel->state = AGWS_STATE_START_CHAR;
    pSel->pSelDat = _CreateSelectData();
    pStudio = x1_RgDrawGetStudio(x1_InstanceOfRgDraw(), 0);
    pSel->pStudio = pStudio;
    _init_camera(x1_RgDrawStudioGetView(pStudio));
    _set_camera(x1_RgDrawStudioGetView(pSel->pStudio));
    pBxx = x1_LoadRgBxx_sub(x1_agwsSelectBxxFileName, x1_agwsSelectSourcePath, 0x827);
    pSel->pBxx = pBxx;
    if (pBxx == 0) {
        x1_RgError(x1_agwsSelectCannotLoadBxxError, x1_agwsSelectSourcePath, 0x829);
    }
    pSel->pAgwsSelTop = _LoadPicList(x1_agwsSelectAgwsTopPicListFileName, pSel->pBxx);
    pSel->pAgwsSel = _LoadPicList(x1_agwsSelectAgwsPicListFileName, pSel->pBxx);
    pSel->pWepSelTop = _LoadPicList(x1_agwsSelectWepTopPicListFileName, pSel->pBxx);
    pSel->pWepSel = _LoadPicList(x1_agwsSelectWepPicListFileName, pSel->pBxx);
    x1_RgPicListSetOffset(pSel->pAgwsSelTop, 0, 0);
    x1_RgPicListSetOffset(pSel->pAgwsSel, 0, 0);
    x1_RgPicListSetOffset(pSel->pWepSelTop, 0, 0);
    x1_RgPicListSetOffset(pSel->pWepSel, 0, 0);
    x1_RgPicListSetDrawEnable(pSel->pAgwsSelTop, 1);
    x1_RgPicListSetDrawEnable(pSel->pAgwsSel, 1);
    x1_RgPicListSetDrawEnable(pSel->pWepSelTop, 0);
    x1_RgPicListSetDrawEnable(pSel->pWepSel, 1);
    pSel->ofsY = 0;
    pSel->ofsX = 0;
    pSel->ofsXBefore = 0;
    pSel->ofsXSerial = 0;
    pSel->pWepListDisp = _CreateWepListDisp(pSel->pBxx);
    pSel->paint = x1_CreateXrgPaint2D_sub(x1_agwsSelectSourcePath, 0x841);
    pSel->pRobot = x1_CreateRgSelectRobot(pSel->pStudio);
    _SinInit();
}

/*
 * Sets pData to the default record: character 0 selected, only character 0
 * available, no weapon names.
 */
void x1_InitRgSelectAGWSData(struct RgSelectAGWSData *pData) {
    unsigned int charID;
    unsigned int i;

    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 2129);
    }
    pData->selectedCharacter = 0;
    pData->availableCharacters = 1;
    for (charID = 0; charID < RG_ACTOR_CHAR_NUM; charID++) {
        for (i = 0; i < RG_EQUIP_TYPE_NUM; i++) {
            pData->weaponName[charID][i][0] = 0;
        }
    }
}

void x1_RgSelectAGWSSetSelectData(RgSelectAGWS *pSel, struct RgSelectAGWSData *pData) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2143);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 2144);
    }
    _SetBaseSelectData(pSel->pSelDat, pData);
}

void x1_RgSelectAGWSGetSelectData(RgSelectAGWS *pSel, struct RgSelectAGWSData *pData) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2152);
    }
    if (pData == 0) {
        x1_assert_prog(x1_agwsSelectAssertDataNotNil, x1_agwsSelectSourcePath, 2153);
    }
    _SaveToBaseData(pSel->pSelDat);
    _GetBaseSelectData(pSel->pSelDat, pData);
}

/* Stores the weapon of each equip type in apCollects and returns the selected character id. */
int x1_RgSelectAGWSGetCollectData(RgSelectAGWS *pSel, RgWeaponEssence **apCollects) {
    SelDat *pSelDat;

    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2169);
    }
    if (apCollects == 0) {
        x1_assert_prog(x1_agwsSelectAssertCollectsNotNil, x1_agwsSelectSourcePath, 2170);
    }
    pSelDat = pSel->pSelDat;
    _GetWepSelection(pSelDat, apCollects);
    return _GetSelectCharID(pSelDat);
}

void x1_RgSelectAGWSSetMode(RgSelectAGWS *pSel, int mode) {
    _SetPlayerModeSelectData(pSel->pSelDat, mode);
}

/*
 * Returns RG_SELECT_AGWS_END_DONE or RG_SELECT_AGWS_END_CANCELLED once the
 * screen has finished, else RG_SELECT_AGWS_END_NONE.
 */
int x1_RgSelectAGWSIsEnd(RgSelectAGWS *pSel) {
    int result;

    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2194);
    }
    switch (pSel->state) {
    case AGWS_STATE_DONE: result = RG_SELECT_AGWS_END_DONE; break;
    case AGWS_STATE_CANCELLED: result = RG_SELECT_AGWS_END_CANCELLED; break;
    default: result = RG_SELECT_AGWS_END_NONE; break;
    }
    return result;
}

int x1_RgSelectAGWSGetCharacter(RgSelectAGWS *pSel) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2213);
    }
    return _GetSelectCharID(pSel->pSelDat);
}

void x1_RgSelectAGWSGetWeapon(RgSelectAGWS *pSel, RgWeaponEssence **apCollects) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2221);
    }
    _GetWepSelection(pSel->pSelDat, apCollects);
}

RgSelectAGWS *x1_CreateRgSelectAGWS(void) {
    RgSelectAGWS *pSel;

    pSel = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgSelectAGWS), x1_agwsSelectSourcePath, 2231);
    x1__InitSelect(pSel);
    return pSel;
}

void x1_DisposeRgSelectAGWS(RgSelectAGWS *pSel) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2239);
    }
    x1__Destruct(pSel);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pSel, x1_agwsSelectSourcePath, 2241);
}

void x1_RgSelectAGWSPassTime(RgSelectAGWS *pSel, float deltaTime) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2249);
    }
    x1__PassTime(pSel, deltaTime);
}

void x1_RgSelectAGWSDisp(RgSelectAGWS *pSel) {
    if (pSel == 0) {
        x1_assert_prog(x1_agwsSelectAssertSelNotNil, x1_agwsSelectSourcePath, 2256);
    }
    x1__Disp(pSel);
}

/*
 * Weapon list text colors, indexed by the selected flag: red for a conflicting
 * weapon, white otherwise.
 */
static RgFontColor s_aRed_1[2] = {{0x50, 0x10, 0x10, 0x7F}, {0x80, 0x20, 0x20, 0x7F}};

static RgFontColor s_aWhite_2[2] = {{0x50, 0x50, 0x50, 0x7F}, {0x80, 0x80, 0x80, 0x7F}};

/* Picture indices of the six pictures of each character cell on the character-select list. */
static RgSelCharPicEntry s_ainPics_3[6] = {{.m_idx = {38, 45, 51, 60, 66, 72}}, {.m_idx = {43, 50, 56, 65, 71, 77}},
                                           {.m_idx = {39, 47, 53, 62, 68, 74}}, {.m_idx = {41, 49, 55, 64, 70, 76}},
                                           {.m_idx = {40, 46, 52, 61, 67, 73}}, {.m_idx = {42, 48, 54, 63, 69, 75}}};

const char x1_agwsSelectAssertCharIdNotNop[32] = "eCharID != RG_ACTOR_CHAR_NOP";

const char x1_agwsSelectAssertNameNotNil[16] = "pszName != NIL";

const char x1_agwsSelectAssertNameArrayNotNil[16] = "aszName != NIL";

const char x1_agwsSelectWepListTextureName[16] = "fnt02on.bmp";

const char x1_agwsSelectAssertTextureNotNil[16] = "pTex != NIL";

const char x1_agwsSelectWepListFrameTextureName[16] = "frm08on.bmp";

const char x1_agwsSelectUpArrowTextureName[24] = "icon_uparrow.bmp";

const char x1_agwsSelectDownArrowTextureName[24] = "icon_downarrow.bmp";

const char x1_agwsSelectDumpTitleFormat[48] = "---------------- %s %d ----------------------\n";

const char x1_agwsSelectDumpCharacterFormat[32] = "char %d (selectable %x)\n";

const char x1_agwsSelectDumpWeaponNameFormat[40] = "   **** char %d type %d : '%s' ***\n";

const char x1_agwsSelectAssertResultNotNil[16] = "pResult != NIL";

const char x1_agwsSelectPlayer1FrameTextureName[16] = "frm12_1p.bmp";

const char x1_agwsSelectPlayer2FrameTextureName[16] = "frm12_2p.bmp";

const char x1_agwsSelectAssertListNotNil[16] = "pList != NIL";

const SelWepPicIdx x1_agwsSelectWepPicIndexTable = {.m_idx = {0, 1, 2}};

const RgPicColor x1_agwsSelectConflictColor = {0x80, 0x20, 0x20, 0x7F};

const RgPicColor x1_agwsSelectNormalColor = {0x80, 0x80, 0x80, 0x7F};

const char x1_agwsSelectAssertPaintNotNil[16] = "pPaint != NIL";

const char x1_agwsSelectUnknownSelectModeFormat[24] = "unknown select mode %d";
