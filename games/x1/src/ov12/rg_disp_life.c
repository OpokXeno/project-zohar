/*
 * OV12 original TU 43: 0x00a25d30..0x00a26a00 (12 functions)
 */
#include "common.h"
#include "x1_frame.h"
#include "zohar/zr.h"
#include "shared.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/rg_disp_life.h"
#include "ov12/rg_gauge.h"
#include "ov12/xrg_paint2d.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_robot.h"
#include "ov12/rg_robot_spec.h"
#include "ov12/rg_font.h"
#include "ov12/rg_bxx.h"
#include "engine/zgs_vec.h"

#define RG_DISP_LIFE_PLAYERS 2
#define RG_DISP_LIFE_MAX_WINS 2
#define RG_DISP_LIFE_AGWS_NAMES 6

/* Life-bar picture slots: three win-count pictures per player. */
#define RG_DISP_LIFE_WIN_PICS_PER_PLAYER 3
/* lifePic[6] and [7] (12 pointers past secondaryBoardPic) are the players' boards. */

/* Blink cycle length of the winner's win picture; elapsedTime wraps after it. */
#define RG_DISP_LIFE_BLINK_PERIOD 1.0f
#define RG_DISP_LIFE_BLINK_HALF 0.5f

/* The timer text counts centiseconds: m'ss"cc. */
#define RG_DISP_LIFE_CENTIS_PER_MINUTE 6000U

/*
 * The AGWS name texture's UV rectangle _GetAgwsNameUVWH fills: u, v feed
 * XrgPaint2DSetUVOffset and w, h feed both XrgPaint2DSetUVSize and the draw
 * call's own width/height.
 */
typedef struct AgwsNameUvwh {
    int u;
    int v;
    int w;
    int h;
} AgwsNameUvwh;

/* One entry of the character-id to name-texture table (32 bytes). */
typedef struct AgwsNameRecord {
    int characterId;
    unsigned char unmodeled_04[12];
    int texture_u;
    int texture_v;
    int texture_width;
    int texture_height;
} AgwsNameRecord;

static void _InitDisp(RgDispLife *pDisp, RgBxx *pBxx, RgFont *timeFont);
static void _DestructDisp(RgDispLife *pDisp);
static int _GetAgwsNameUVWH(int nameIndex, AgwsNameUvwh *uvwh);

extern const char x1_dispLifeAssertBxxNotNil[];
extern const char x1_dispLifeAssertTimeFontNotNil[];
extern const char x1_dispLifeAgwsNamePictureName[];
extern const char x1_dispLifeLeftWindow0PictureName[];
extern const char x1_dispLifeLeftWindow1PictureName[];
extern const char x1_dispLifeLeftWindow2PictureName[];
extern const char x1_dispLifeRightWindow0PictureName[];
extern const char x1_dispLifeRightWindow1PictureName[];
extern const char x1_dispLifeRightWindow2PictureName[];
extern const char x1_dispLifeLeftBarPictureName[];
extern const char x1_dispLifeRightBarPictureName[];
extern const char x1_dispLifeBarTop1PictureName[];
extern const char x1_dispLifeBarTopDeadPictureName[];
extern const char x1_dispLifeBarTop2PictureName[];
static int s_anPos_1[2][2];

static AgwsNameRecord s_aCharIDToUVWH_0[RG_DISP_LIFE_AGWS_NAMES] = {
    {0, {0}, 0, 0, 88, 16},  {2, {0}, 168, 0, 80, 16}, {4, {0}, 88, 0, 80, 16},
    {5, {0}, 0, 32, 88, 16}, {3, {0}, 88, 32, 80, 16}, {1, {0}, 168, 32, 80, 16}};

const char x1_dispLifeAssertPictureNotNil[] = "pPic != NIL";

const char x1_dispLifeSourcePath[] = "../rg_disp_life.euc.c";

const char x1_dispLifeAssertDispNotNil[] = "pDisp != NIL";

const char x1_dispLifePrimaryBoardPictureName[] = "board_na.bmp";

const char x1_dispLifeSecondaryBoardPictureName[] = "board_nb.bmp";

const char x1_dispLifeVsPrimaryBoardPictureName[] = "board_nc.bmp";

const char x1_dispLifeVsSecondaryBoardPictureName[16] = "board_nd.bmp";

/*
 * Looks up the name-texture record for a character id and copies its UV
 * rectangle to uvwh. Returns 1 when found, 0 otherwise.
 */
static int _GetAgwsNameUVWH(int nameIndex, AgwsNameUvwh *uvwh) {
    unsigned int index;

    for (index = 0; index < RG_DISP_LIFE_AGWS_NAMES; index++) {
        if (s_aCharIDToUVWH_0[index].characterId == nameIndex) {
            /*
             * Each record is 32 bytes, with an aligned 16-byte UVWH vector
             * at +0x10, copied as one 16-byte block into the output object.
             */
            zgs_vec_store(uvwh, zgs_vec_load(&s_aCharIDToUVWH_0[index].texture_u));
            return 1;
        }
    }
    return 0;
}

/* Draws the character's name from the AGWS name texture at (x, y). */
static void _DispAgwsName(XrgPaint2D *paint, RgBxxPic *pPic, int nameIndex, int x, int y) {
    AgwsNameUvwh uvwh;

    if (pPic == 0) {
        x1_assert_prog(x1_dispLifeAssertPictureNotNil, x1_dispLifeSourcePath, 100);
    }
    if (_GetAgwsNameUVWH(nameIndex, &uvwh) && (pPic != 0)) {
        x1_XrgPaint2DUseTexture(paint, pPic);
        x1_XrgPaint2DSetUVOffset(paint, uvwh.u, uvwh.v);
        x1_XrgPaint2DSetUVSize(paint, uvwh.w, uvwh.h);
        x1_XrgPaint2DAlpha(paint, 0);
        x1_XrgPaint2DDrawXYWH(paint, 0, x, y, uvwh.w, uvwh.h);
    }
}

/*
 * Fills a new display object: looks up its board, window and bar pictures in
 * pBxx, creates the two life gauges and the paint object.
 */
static void _InitDisp(RgDispLife *pDisp, RgBxx *pBxx, RgFont *timeFont) {
    unsigned int i;

    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 117);
    }
    if (pBxx == 0) {
        x1_assert_prog(x1_dispLifeAssertBxxNotNil, x1_dispLifeSourcePath, 118);
    }
    if (timeFont == 0) {
        x1_assert_prog(x1_dispLifeAssertTimeFontNotNil, x1_dispLifeSourcePath, 119);
    }
    pDisp->timeFont = timeFont;
    pDisp->timer = 0.0f;
    pDisp->vsMode = 0;
    pDisp->dispBxx = pBxx;
    pDisp->primaryBoardPic = x1_RgBxxGetPic(pBxx, x1_dispLifePrimaryBoardPictureName);
    pDisp->secondaryBoardPic = x1_RgBxxGetPic(pBxx, x1_dispLifeSecondaryBoardPictureName);
    pDisp->agwsNamePic = x1_RgBxxGetPic(pBxx, x1_dispLifeAgwsNamePictureName);
    pDisp->lifePic[0] = x1_RgBxxGetPic(pBxx, x1_dispLifeLeftWindow0PictureName);
    pDisp->lifePic[1] = x1_RgBxxGetPic(pBxx, x1_dispLifeLeftWindow1PictureName);
    pDisp->lifePic[2] = x1_RgBxxGetPic(pBxx, x1_dispLifeLeftWindow2PictureName);
    pDisp->lifePic[3] = x1_RgBxxGetPic(pBxx, x1_dispLifeRightWindow0PictureName);
    pDisp->lifePic[4] = x1_RgBxxGetPic(pBxx, x1_dispLifeRightWindow1PictureName);
    pDisp->lifePic[5] = x1_RgBxxGetPic(pBxx, x1_dispLifeRightWindow2PictureName);
    pDisp->lifePic[6] = x1_RgBxxGetPic(pBxx, x1_dispLifeLeftBarPictureName);
    pDisp->lifePic[7] = x1_RgBxxGetPic(pBxx, x1_dispLifeRightBarPictureName);
    pDisp->winnerMask = 0;
    pDisp->elapsedTime = 0.0f;
    pDisp->timerBefore = 0.0f;
    pDisp->timerSerial = 0;
    for (i = 0; i < RG_DISP_LIFE_PLAYERS; ++i) {
        RgGaugeDisp *gaugeDisp;
        RgBxxPic *barPic;
        RgBxxPic *restPic;

        pDisp->robots[i] = 0;
        pDisp->gauge[i] = x1_CreateRgGauge();
        pDisp->winCount[i] = 0;
        gaugeDisp = x1_RgGaugeGetDisp(pDisp->gauge[i]);
        if (i == 0) {
            barPic = x1_RgBxxGetPic(pBxx, x1_dispLifeBarTop1PictureName);
            restPic = x1_RgBxxGetPic(pBxx, x1_dispLifeBarTopDeadPictureName);
            x1_RgGaugeDispSetTex(gaugeDisp, barPic, restPic);
            x1_RgGaugeDispSetBarUVWH(gaugeDisp, 14, 8, 183, 12);
            x1_RgGaugeDispSetRestUVWH(gaugeDisp, 0, 0, 0, 12);
            x1_RgGaugeDispSetAlpha(gaugeDisp, 1);
            x1_RgGaugeDispSetPos(gaugeDisp, 142, 24);
        } else {
            barPic = x1_RgBxxGetPic(pBxx, x1_dispLifeBarTop2PictureName);
            restPic = x1_RgBxxGetPic(pBxx, x1_dispLifeBarTopDeadPictureName);
            x1_RgGaugeDispSetTex(gaugeDisp, barPic, restPic);
            x1_RgGaugeDispSetBarUVWH(gaugeDisp, 11, 15, 183, 12);
            x1_RgGaugeDispSetRestUVWH(gaugeDisp, 0, 0, 0, 12);
            x1_RgGaugeDispSetAlpha(gaugeDisp, 1);
            x1_RgGaugeDispSetPos(gaugeDisp, 187, 47);
        }
    }
    pDisp->paint = x1_CreateXrgPaint2D_sub(x1_dispLifeSourcePath, 181);
    x1_XrgPaint2DSetDrawPrio(pDisp->paint, 4);
}

static void _DestructDisp(RgDispLife *pDisp) {
    unsigned int i;

    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 188);
    }
    for (i = 0; i < RG_DISP_LIFE_PLAYERS; i++) {
        x1_DisposeRgGauge(pDisp->gauge[i]);
    }
    x1_DisposeXrgPaint2D_sub(pDisp->paint, x1_dispLifeSourcePath, 192);
}

RgDispLife *x1_CreateRgDispLife(RgBxx *dispTex, RgFont *timeFont) {
    RgDispLife *pDisp;

    pDisp = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgDispLife), x1_dispLifeSourcePath, 0xC7);
    _InitDisp(pDisp, dispTex, timeFont);
    return pDisp;
}

void x1_DisposeRgDispLife(RgDispLife *pDisp) {
    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 0xCF);
    }
    _DestructDisp(pDisp);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDisp, x1_dispLifeSourcePath, 0xD1);
}

void x1_RgDispLifeSetRobot(RgDispLife *pDisp, RgStatus *pRobot1, RgStatus *pRobot2) {
    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 0xDB);
    }
    pDisp->robots[0] = pRobot1;
    pDisp->robots[1] = pRobot2;
}

void x1_RgDispLifeSetTimer(RgDispLife *pDisp, float timer) {
    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 0xE5);
    }
    if (timer >= 0.0f) {
        if (x1_RgShownTrack && pDisp->timerSerial != x1_RgShownSerial) {
            /* The first timer of a logic frame: the picture starts from the one before. */
            pDisp->timerBefore = pDisp->timerSerial != 0 ? pDisp->timer : timer;
            pDisp->timerSerial = x1_RgShownSerial;
        }
        pDisp->timer = timer;
    }
}

static inline int _ClampWin(int count, int lo, int hi) {
    if (count < lo) {
        return lo;
    }
    return count > hi ? hi : count;
}

/* Stores both win counts, clamped to 0..RG_DISP_LIFE_MAX_WINS, and the winner mask. */
void x1_RgDispLifeSetWin(RgDispLife *pDisp, int win1P, int win2P, int winnerMask) {
    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 0xEE);
    }
    pDisp->winCount[0] = _ClampWin(win1P, 0, RG_DISP_LIFE_MAX_WINS);
    pDisp->winCount[1] = _ClampWin(win2P, 0, RG_DISP_LIFE_MAX_WINS);
    pDisp->winnerMask = winnerMask;
}

/* Switches the board pictures between the normal set and the VS-mode set. */
void x1_RgDispLifeSetVsMode(RgDispLife *pDisp, int vsMode) {
    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 250);
    }

    pDisp->vsMode = vsMode;
    if (vsMode != 0) {
        pDisp->primaryBoardPic = x1_RgBxxGetPic(pDisp->dispBxx, x1_dispLifeVsPrimaryBoardPictureName);
        pDisp->secondaryBoardPic = x1_RgBxxGetPic(pDisp->dispBxx, x1_dispLifeVsSecondaryBoardPictureName);
    } else {
        pDisp->primaryBoardPic = x1_RgBxxGetPic(pDisp->dispBxx, x1_dispLifePrimaryBoardPictureName);
        pDisp->secondaryBoardPic = x1_RgBxxGetPic(pDisp->dispBxx, x1_dispLifeSecondaryBoardPictureName);
    }
}

/* Updates the life gauges (taking life from the robots when set) and advances the blink timer. */
void x1_RgDispLifePassTime(RgDispLife *pDisp, float deltaTime) {
    unsigned int i;

    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 272);
    }
    for (i = 0; i < RG_DISP_LIFE_PLAYERS; i++) {
        if (pDisp->robots[i] != 0) {
            x1_RgGaugeSetValue(pDisp->gauge[i], x1_RgRobotGetLife(pDisp->robots[i]));
        }
        x1_RgGaugePassTime(pDisp->gauge[i], deltaTime);
    }
    pDisp->elapsedTime += deltaTime;
    if (pDisp->elapsedTime > RG_DISP_LIFE_BLINK_PERIOD) {
        pDisp->elapsedTime = 0.0f;
    }
}

/*
 * The parts of the board pictures in a wider picture: the second robot's gauge box, plate and
 * label go to the right edge, the rest to the left. The short line that joined the timer to the
 * second robot's gauge box is left out, as the two no longer lie side by side.
 */
static const XrgPaint2DPart s_aBoardParts[] = {
    {0, 0, 512, 28, ZR_ANCHOR_LEFT},     {0, 28, 395, 41, ZR_ANCHOR_LEFT},   {0, 41, 176, 66, ZR_ANCHOR_LEFT},
    {0, 66, 160, 448, ZR_ANCHOR_LEFT},   {160, 76, 180, 448, ZR_ANCHOR_LEFT}, {395, 28, 512, 41, ZR_ANCHOR_RIGHT},
    {176, 41, 512, 66, ZR_ANCHOR_RIGHT}, {180, 66, 512, 448, ZR_ANCHOR_RIGHT},
};

/*
 * Draws the boards, timer text, robot name plates, gauges and win-count
 * pictures, then flushes the paint object.
 */
void x1_RgDispLifeDisp(RgDispLife *pDisp) {
    XrgPaint2D *paint;
    RgBxxPic **playerPics;
    RgBxxPic **pBoard;
    char x1_timeText[32];
    unsigned int centis;
    unsigned int i;
    int clampBase;
    int countBase;

    if (pDisp == 0) {
        x1_assert_prog(x1_dispLifeAssertDispNotNil, x1_dispLifeSourcePath, 293);
    }
    paint = pDisp->paint;
    /* The first player's plate, timer, name, gauge and win count hug the left edge, the second
     * player's the right edge. The board pictures lie across the screen and are drawn by parts. */
    if (pDisp->secondaryBoardPic != 0) {
        x1_XrgPaint2DDrawParts(paint, pDisp->secondaryBoardPic, 0, 0x10, 0, s_aBoardParts,
                               sizeof(s_aBoardParts) / sizeof(s_aBoardParts[0]));
    }
    if (pDisp->primaryBoardPic != 0) {
        x1_XrgPaint2DDrawParts(paint, pDisp->primaryBoardPic, 0, 0, 0, s_aBoardParts,
                               sizeof(s_aBoardParts) / sizeof(s_aBoardParts[0]));
    }

    /* Timer text: minutes, seconds and centiseconds. */
    if (x1_RgShownReached < 1.0f && pDisp->timerSerial == x1_RgShownSerial) {
        centis =
            (unsigned int)zgs_console_to_uint(floorf(x1_RgShownBetween(pDisp->timerBefore, pDisp->timer) * 100.0f));
    } else {
        centis = (unsigned int)zgs_console_to_uint(floorf(pDisp->timer * 100.0f));
    }
    x1_timeText[0] = (char)('0' + (centis / (RG_DISP_LIFE_CENTIS_PER_MINUTE * 10U)) % 10U);
    x1_timeText[1] = (char)('0' + (centis / RG_DISP_LIFE_CENTIS_PER_MINUTE) % 10U);
    x1_timeText[2] = '\'';
    centis %= RG_DISP_LIFE_CENTIS_PER_MINUTE;
    x1_timeText[3] = (char)('0' + (centis / 1000U) % 10U);
    x1_timeText[4] = (char)('0' + (centis / 100U) % 10U);
    x1_timeText[5] = '"';
    x1_timeText[6] = (char)('0' + (centis / 10U) % 10U);
    x1_timeText[7] = (char)('0' + centis % 10U);
    x1_timeText[8] = '\0';
    x1_frame_anchor_set(ZR_ANCHOR_LEFT);
    x1_RgFontStr(paint, pDisp->timeFont, x1_timeText, 62, 61, 0);

    /* Name plates for the robots that are set. */
    if (pDisp->agwsNamePic != 0) {
        for (i = 0; i < 2; i++) {
            RgStatus *robot = pDisp->robots[i];

            if (robot != 0) {
                int nameIndex = x1_RgRobotGetSpec(robot)->charID;
                int nameX;
                int nameY;

                if (i == 0) {
                    nameX = 26;
                    nameY = 20;
                } else {
                    nameX = 406;
                    nameY = 46;
                }
                x1_frame_anchor_set(i == 0 ? ZR_ANCHOR_LEFT : ZR_ANCHOR_RIGHT);
                _DispAgwsName(pDisp->paint, pDisp->agwsNamePic, nameIndex, nameX, nameY);
            }
        }
    }

    /* Gauge bars. */
    i = 0;
    pBoard = &pDisp->secondaryBoardPic;
    for (; i < RG_DISP_LIFE_PLAYERS; i++) {
        x1_frame_anchor_set(i == 0 ? ZR_ANCHOR_LEFT : ZR_ANCHOR_RIGHT);
        x1_RgGaugeDraw(pDisp->gauge[i], paint);
    }
    playerPics = pBoard + 12;

    /*
     * Per player: the win-count picture, or for the winner the clamped
     * picture during the second half of each blink cycle.
     */
    clampBase = 0;
    countBase = 0;
    for (i = 0; i < 2; i++) {
        int winCount = pDisp->winCount[i];
        int lastWin = winCount - 1;
        int clamped;
        int winBit;
        RgBxxPic *countPic;
        RgBxxPic *clampPic;

        countPic = pDisp->lifePic[countBase + winCount];
        countBase += RG_DISP_LIFE_WIN_PICS_PER_PLAYER;
        clamped = _ClampWin(lastWin, 0, RG_DISP_LIFE_MAX_WINS);
        clampPic = pDisp->lifePic[clampBase + clamped];
        clampBase += RG_DISP_LIFE_WIN_PICS_PER_PLAYER;

        x1_frame_anchor_set(i == 0 ? ZR_ANCHOR_LEFT : ZR_ANCHOR_RIGHT);
        x1_XrgPaint2DUseTexture(paint, playerPics[i]);
        x1_XrgPaint2DAlpha(paint, 0);
        x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, s_anPos_1[i][0], s_anPos_1[i][1], 0, 0);

        winBit = 1 << i;
        if ((pDisp->winnerMask & winBit) && pDisp->elapsedTime > RG_DISP_LIFE_BLINK_HALF) {
            x1_XrgPaint2DUseTexture(paint, clampPic);
        } else {
            x1_XrgPaint2DUseTexture(paint, countPic);
        }
        x1_XrgPaint2DAlpha(paint, 0);
        x1_XrgPaint2DDrawXYWH(paint, XRG_PAINT2D_MODE_PIC_SIZE, s_anPos_1[i][0], s_anPos_1[i][1], 0, 0);
    }
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x1_XrgPaint2DFlush(paint);
}

static int s_anPos_1[2][2] = {{0, 64}, {464, 64}};

const char x1_dispLifeAssertBxxNotNil[16] = "pBxx != NIL";

const char x1_dispLifeAssertTimeFontNotNil[24] = "pTimeFont != NIL";

const char x1_dispLifeAgwsNamePictureName[16] = "agwsname.bmp";

const char x1_dispLifeLeftWindow0PictureName[16] = "l_a_0win.bmp";

const char x1_dispLifeLeftWindow1PictureName[16] = "l_a_1win.bmp";

const char x1_dispLifeLeftWindow2PictureName[16] = "l_a_2win.bmp";

const char x1_dispLifeRightWindow0PictureName[16] = "r_a_0win.bmp";

const char x1_dispLifeRightWindow1PictureName[16] = "r_a_1win.bmp";

const char x1_dispLifeRightWindow2PictureName[16] = "r_a_2win.bmp";

const char x1_dispLifeLeftBarPictureName[16] = "left_b.bmp";

const char x1_dispLifeRightBarPictureName[16] = "right_b.bmp";

const char x1_dispLifeBarTop1PictureName[16] = "bar_top1.bmp";

const char x1_dispLifeBarTopDeadPictureName[16] = "bar_topd.bmp";

const char x1_dispLifeBarTop2PictureName[16] = "bar_top2.bmp";
