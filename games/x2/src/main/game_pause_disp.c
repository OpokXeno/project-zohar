#include "common.h"
#include "shared.h"
#include "main/game_snap_shot.h"
#include "main/xgl_font.h"
#include "main/game_pause_disp.h"
#include "main/xgl_render.h"
#include "x2_text.h"
#include "x2_draw.h"
#include "x2_frame.h"
#include "x2_symbols.h"

#include <string.h>

#define PAUSE_TEXT_COLOR 0xFFFFFF /* white */
#define PAUSE_SCREEN_CENTER_X 256

/* "Pause" title text, in the game's string encoding (control bytes precede the glyphs). */
extern char x2_pauseTitleText[16];
/* "button: Skip and proceed" hint. */
extern char x2_pauseSkipHintText[48];
/* "START button: Cancel Pause" hint. */
extern char x2_pauseCancelHintText[48];
/* One-shot draw hook: set when the pause starts, cleared after the title is drawn. */
void x2_pauseDrawTitleHook(XglPacket *packet);

/* The pause backdrop: black at half the full alpha 0x80, over the whole picture (the corners in the original's
 * drawing space, sixteenths of a pixel with the origin added). */
#define PAUSE_SHADE_RGBA 0x40000000u
#define PAUSE_SHADE_X0 0x6FF8
#define PAUSE_SHADE_Y0 0x71F7
#define PAUSE_SHADE_X1 0x8FF8
#define PAUSE_SHADE_Y1 0x8DF7

/*
 * Dims the picture for the pause: one untextured black sprite at alpha 0x40 over the whole picture, mixed as
 * (Cs - Cd) * As + Cd, so the picture keeps half its brightness. The alpha test never passes and a failing pixel
 * still writes its colour (not its depth), the depth test always passes: the colour is written, the depth is not.
 * The original limited it to x 0..511, y 0..511. The shade covers the whole of a wider picture.
 */
static void pauseEmitBackdrop(void) {
    ZrState state;
    X2DrawVertex corners[2];

    x2_draw_state(&state);
    x2_draw_blend(&state, 0, 1, 0, 1, 0);
    x2_draw_test(&state, 1, 0, 0, 1, 0, 0, 1, 1);
    state.anchor = ZR_ANCHOR_FILL;
    memset(corners, 0, sizeof(corners));
    corners[0].x = X2_DRAW_X(PAUSE_SHADE_X0);
    corners[0].y = X2_DRAW_Y(PAUSE_SHADE_Y0);
    corners[1].x = X2_DRAW_X(PAUSE_SHADE_X1);
    corners[1].y = X2_DRAW_Y(PAUSE_SHADE_Y1);
    corners[1].rgba = PAUSE_SHADE_RGBA;
    /* The shade belongs to the pause screen's interface, whoever draws it. */
    x2_frame_layer_begin(ZR_LAYER_INTERFACE);
    x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, 0, 0);
    x2_frame_layer_end();
}

/* xglFontPrintExtFunc callback: adds the pause backdrop in the font's draw order. The draw changed the frame's state,
 * so the font gets its own back. */
void x2_DrawShadow(FontDrawCursor *cursor, void *argument) {
    (void)argument;
    pauseEmitBackdrop();
    x2_xglFontReloadTexture(cursor, 0);
}

/* One-shot draw hook: adds the pause backdrop to the packet, draws the title, then clears itself. */
void x2_pauseDrawTitleHook(XglPacket *packet) {
    int width;

    (void)packet;
    pauseEmitBackdrop();
    width = x2_xglFontGetStringWidth(x2_pauseTitleText);
    x2_xglFontPrint(PAUSE_SCREEN_CENTER_X - width / 2, 200, PAUSE_TEXT_COLOR, x2_pauseTitleText);
    x2_xglFontFlush();
    x2_pauseDrawHook[0] = 0;
}

/* Draws the "Pause" title centred at y 200 of the screen when visible is nonzero. */
void x2_pauseDrawTitle(int visible) {
    int width;

    if (visible != 0) {
        x2_xglFontPrintExtFunc(PAUSE_TEXT_COLOR, x2_DrawShadow, 0);
        width = x2_xglFontGetStringWidth(x2_pauseTitleText);
        x2_xglFontPrint(PAUSE_SCREEN_CENTER_X - width / 2, 200, PAUSE_TEXT_COLOR, x2_pauseTitleText);
    }
}

void x2_pauseStart(void) {
    x2_pauseDrawHook[0] = x2_pauseDrawTitleHook;
    x2_GameSnapShotCheck();
    x2_pauseDrawTitle(0);
}

void x2_GamePauseDispBG(void) {
    pauseEmitBackdrop();
}

/* Draws the two button hints; a zero skip_hidden also draws the skip-and-proceed hint above the cancel hint. */
void x2_pauseDrawHints(int skip_hidden) {
    int width;

    if (skip_hidden == 0) {
        width = x2_xglFontGetStringWidth(x2_pauseSkipHintText);
        x2_xglFontPrint(PAUSE_SCREEN_CENTER_X - width / 2, 256, PAUSE_TEXT_COLOR, x2_pauseSkipHintText);
    }
    width = x2_xglFontGetStringWidth(x2_pauseCancelHintText);
    x2_xglFontPrint(PAUSE_SCREEN_CENTER_X - width / 2, 288, PAUSE_TEXT_COLOR, x2_pauseCancelHintText);
}

void x2_pauseDrawScreen(void) {
    x2_pauseDrawTitle(1);
    x2_GamePauseDispBG();
    x2_pauseDrawHints(0);
}

/* PORT: the pause screen of a movie is drawn when it opens and then stands as a picture. So that
 * it follows the button symbols shown (x2_symbols.h), the picture under it is kept when it opens,
 * and when the set of symbols changes the screen is drawn again over it, on two frames as when it
 * opened. */
static int sKeptSymbols;
static int sDrawAgain;

void x2_GamePauseDispKeep(void) {
    zr_target_capture(x2_frame_current(), X2_FRAME_CAPTURE_PAUSE);
    sKeptSymbols = x2_symbols_xbox();
    sDrawAgain = 0;
}

void x2_GamePauseDispFollow(int skip_hidden) {
    if (x2_symbols_xbox() != sKeptSymbols) {
        sKeptSymbols = x2_symbols_xbox();
        sDrawAgain = 2;
        zr_fx_draw_capture(x2_frame_current(), X2_FRAME_CAPTURE_PAUSE, 0, 0, 0x80808080u);
    }
    if (sDrawAgain != 0) {
        sDrawAgain--;
        x2_GamePauseDispEvent(skip_hidden);
    }
}

void x2_GamePauseDispEvent(int skip_hidden) {
    x2_pauseDrawTitle(1);
    x2_pauseDrawHints(skip_hidden);
}

char x2_pauseTitleText[16] = X2_TEXT_ARRAY(X2_TEXT_MAIN_PAUSE_TITLE_TEXT);

/* JP: △ button: Skip and proceed
 * EN: (Triangle) button: Skip and proceed */
char x2_pauseSkipHintText[48] = X2_TEXT_ARRAY(X2_TEXT_MAIN_PAUSE_SKIP_HINT_TEXT);

char x2_pauseCancelHintText[48] = X2_TEXT_ARRAY(X2_TEXT_MAIN_PAUSE_CANCEL_HINT_TEXT);

extern const char x2_mapKowaremonoDataName[];
extern const char x2_mapTreasureBoxDataName[];
extern const char x2_mapEnemyOrderDataName[];
extern const char x2_mapSplineDataName[];
extern const char x2_mapTra001PxyName[];
extern const char x2_mapTra001TxyName[];
extern const char x2_mapTra002PxyName[];
extern const char x2_mapTra002TxyName[];
extern const char x2_mapTra003PxyName[];
extern const char x2_mapTra003TxyName[];
extern const char x2_mapTra004PxyName[];
extern const char x2_mapTra004TxyName[];
extern const char x2_mapTre001PxyName[];
extern const char x2_mapTre001TxyName[];
extern const char x2_mapTre002PxyName[];
extern const char x2_mapTre002TxyName[];
extern const char x2_mapTre101PxyName[];
extern const char x2_mapTre101TxyName[];
extern const char x2_mapSavePPxyName[];
extern const char x2_mapSavePTxyName[];
extern const char x2_mapSaveP2PxyName[];
extern const char x2_mapSaveP2TxyName[];
extern const char x2_mapEvsPPxyName[];
extern const char x2_mapEvsPTxyName[];
extern const char x2_mapRetPPxyName[];
extern const char x2_mapRetPTxyName[];
extern const char x2_mapRetP2PxyName[];
extern const char x2_mapRetP2TxyName[];
extern const char x2_mapItem001PxyName[];
extern const char x2_mapItem001TxyName[];
extern const char x2_mapItem002PxyName[];
extern const char x2_mapItem002TxyName[];
extern const char x2_mapItem101PxyName[];
extern const char x2_mapItem101TxyName[];
extern const char x2_mapItem102PxyName[];
extern const char x2_mapItem102TxyName[];
extern const char x2_mapItem103PxyName[];
extern const char x2_mapItem103TxyName[];
extern const char x2_mapItem003PxyName[];
extern const char x2_mapItem003TxyName[];
extern const char x2_mapItem004PxyName[];
extern const char x2_mapItem004TxyName[];
extern const char x2_mapItem005PxyName[];
extern const char x2_mapItem005TxyName[];
extern const char x2_mapItem006PxyName[];
extern const char x2_mapItem006TxyName[];
extern const char x2_mapItem007PxyName[];
extern const char x2_mapItem007TxyName[];
extern const char x2_mapItem008PxyName[];
extern const char x2_mapItem008TxyName[];
extern const char x2_mapItem009PxyName[];
extern const char x2_mapItem009TxyName[];
extern const char x2_mapItem010PxyName[];
extern const char x2_mapItem010TxyName[];
const char *x2_mapObjectResourceNames[56] = {x2_mapKowaremonoDataName,
                                          x2_mapTreasureBoxDataName,
                                          x2_mapEnemyOrderDataName,
                                          x2_mapSplineDataName,
                                          x2_mapTra001PxyName,
                                          x2_mapTra001TxyName,
                                          x2_mapTra002PxyName,
                                          x2_mapTra002TxyName,
                                          x2_mapTra003PxyName,
                                          x2_mapTra003TxyName,
                                          x2_mapTra004PxyName,
                                          x2_mapTra004TxyName,
                                          x2_mapTre001PxyName,
                                          x2_mapTre001TxyName,
                                          x2_mapTre002PxyName,
                                          x2_mapTre002TxyName,
                                          x2_mapTre101PxyName,
                                          x2_mapTre101TxyName,
                                          x2_mapSavePPxyName,
                                          x2_mapSavePTxyName,
                                          x2_mapSaveP2PxyName,
                                          x2_mapSaveP2TxyName,
                                          x2_mapEvsPPxyName,
                                          x2_mapEvsPTxyName,
                                          x2_mapRetPPxyName,
                                          x2_mapRetPTxyName,
                                          x2_mapRetP2PxyName,
                                          x2_mapRetP2TxyName,
                                          x2_mapItem001PxyName,
                                          x2_mapItem001TxyName,
                                          x2_mapItem002PxyName,
                                          x2_mapItem002TxyName,
                                          x2_mapItem101PxyName,
                                          x2_mapItem101TxyName,
                                          x2_mapItem102PxyName,
                                          x2_mapItem102TxyName,
                                          x2_mapItem103PxyName,
                                          x2_mapItem103TxyName,
                                          x2_mapItem003PxyName,
                                          x2_mapItem003TxyName,
                                          x2_mapItem004PxyName,
                                          x2_mapItem004TxyName,
                                          x2_mapItem005PxyName,
                                          x2_mapItem005TxyName,
                                          x2_mapItem006PxyName,
                                          x2_mapItem006TxyName,
                                          x2_mapItem007PxyName,
                                          x2_mapItem007TxyName,
                                          x2_mapItem008PxyName,
                                          x2_mapItem008TxyName,
                                          x2_mapItem009PxyName,
                                          x2_mapItem009TxyName,
                                          x2_mapItem010PxyName,
                                          x2_mapItem010TxyName,
                                          0,
                                          0};

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_ARRAY_CELL(x2_pauseTitleText, X2_TEXT_MAIN_PAUSE_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_pauseSkipHintText, X2_TEXT_MAIN_PAUSE_SKIP_HINT_TEXT),
    X2_TEXT_ARRAY_CELL(x2_pauseCancelHintText, X2_TEXT_MAIN_PAUSE_CANCEL_HINT_TEXT),
};
X2_TEXT_CELLS(x2_text_cells)
