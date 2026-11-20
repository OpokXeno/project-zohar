#include "common.h"
#include "shared.h"
#include "main/game_snap_shot.h"
#include "main/xgl_font.h"
#include "main/xgl_packet.h"
#include "main/game_pause_disp.h"
#include "main/xgl_render.h"

#define PAUSE_TEXT_COLOR 0xFFFFFF /* white */
#define PAUSE_SCREEN_CENTER_X 256

/* 8 quadwords of direct GIF/VIF data: the pause backdrop state added to the packet. */
extern u8 x2_pauseBackdropPacket[128];
/* "Pause" title text, in the game's string encoding (control bytes precede the glyphs). */
extern char x2_pauseTitleText[16];
/* "button: Skip and proceed" hint. */
extern char x2_pauseSkipHintText[48];
/* "START button: Cancel Pause" hint. */
extern char x2_pauseCancelHintText[48];
/* One-shot draw hook: set when the pause starts, cleared after the title is drawn. */
/* One-shot draw hook: adds the pause backdrop to the packet, draws the title, then clears itself. */ void
x2_pauseDrawTitleHook(XglPacket *packet);

void x2_DrawShadow(FontDrawCursor *cursor, void *argument) {
    sceVif1PkAddDirectDataN(cursor->packet, x2_pauseBackdropPacket, 8);
}

/* One-shot draw hook: adds the pause backdrop to the packet, draws the title, then clears itself. */
void x2_pauseDrawTitleHook(XglPacket *packet) {
    int width;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, x2_pauseBackdropPacket, 8);
    sceVif1PkCloseDirectHLCode(packet);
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
    sceVif1PkRef(x2_xglPacketGetCurrent(), x2_pauseBackdropPacket, 8, 0, 0, 0);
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

void x2_GamePauseDispEvent(int skip_hidden) {
    x2_pauseDrawTitle(1);
    x2_pauseDrawHints(skip_hidden);
}

char x2_pauseTitleText[16] = "\013\r\003\031\003Pause\031";

u8 x2_pauseBackdropPacket[128] = {
    0,  0, 0, 0,  0,  0, 0, 0, 0,   0,   0, 0, 7,   0,   0,  81, 1, 128, 0,   0,   0,  64, 35,  96,  238, 30,
    85, 0, 0, 0,  0,  0, 0, 0, 255, 1,   0, 0, 255, 1,   64, 0,  0, 0,   0,   0,   0,  0,  1,   16,  3,   0,
    0,  0, 0, 0,  71, 0, 0, 0, 0,   0,   0, 0, 68,  0,   0,  0,  0, 0,   0,   0,   66, 0,  0,   0,   0,   0,
    0,  0, 0, 0,  0,  0, 0, 0, 0,   0,   0, 0, 0,   0,   64, 0,  0, 0,   248, 111, 0,  0,  247, 113, 0,   0,
    0,  0, 0, 64, 0,  0, 0, 0, 248, 143, 0, 0, 247, 141, 0,  0,  0, 0,   0,   64,  0,  0,  0,   0};

/* JP: △ button: Skip and proceed
 * EN: (Triangle) button: Skip and proceed */
char x2_pauseSkipHintText[48] = "\013\r\003\014 \200 \242\244\013\r\003\014\200\200\200\031\003 button: Skip and proceed";

char x2_pauseCancelHintText[48] = "\013\r\003\031\003START button: Cancel Pause\031";

extern char x2_mapKowaremonoDataName[];
extern char x2_mapTreasureBoxDataName[];
extern char x2_mapEnemyOrderDataName[];
extern char x2_mapSplineDataName[];
extern char x2_mapTra001PxyName[];
extern char x2_mapTra001TxyName[];
extern char x2_mapTra002PxyName[];
extern char x2_mapTra002TxyName[];
extern char x2_mapTra003PxyName[];
extern char x2_mapTra003TxyName[];
extern char x2_mapTra004PxyName[];
extern char x2_mapTra004TxyName[];
extern char x2_mapTre001PxyName[];
extern char x2_mapTre001TxyName[];
extern char x2_mapTre002PxyName[];
extern char x2_mapTre002TxyName[];
extern char x2_mapTre101PxyName[];
extern char x2_mapTre101TxyName[];
extern char x2_mapSavePPxyName[];
extern char x2_mapSavePTxyName[];
extern char x2_mapSaveP2PxyName[];
extern char x2_mapSaveP2TxyName[];
extern char x2_mapEvsPPxyName[];
extern char x2_mapEvsPTxyName[];
extern char x2_mapRetPPxyName[];
extern char x2_mapRetPTxyName[];
extern char x2_mapRetP2PxyName[];
extern char x2_mapRetP2TxyName[];
extern char x2_mapItem001PxyName[];
extern char x2_mapItem001TxyName[];
extern char x2_mapItem002PxyName[];
extern char x2_mapItem002TxyName[];
extern char x2_mapItem101PxyName[];
extern char x2_mapItem101TxyName[];
extern char x2_mapItem102PxyName[];
extern char x2_mapItem102TxyName[];
extern char x2_mapItem103PxyName[];
extern char x2_mapItem103TxyName[];
extern char x2_mapItem003PxyName[];
extern char x2_mapItem003TxyName[];
extern char x2_mapItem004PxyName[];
extern char x2_mapItem004TxyName[];
extern char x2_mapItem005PxyName[];
extern char x2_mapItem005TxyName[];
extern char x2_mapItem006PxyName[];
extern char x2_mapItem006TxyName[];
extern char x2_mapItem007PxyName[];
extern char x2_mapItem007TxyName[];
extern char x2_mapItem008PxyName[];
extern char x2_mapItem008TxyName[];
extern char x2_mapItem009PxyName[];
extern char x2_mapItem009TxyName[];
extern char x2_mapItem010PxyName[];
extern char x2_mapItem010TxyName[];
const char *x2_mapObjectResourceNames[56] = {(char *)x2_mapKowaremonoDataName,
                                          (char *)x2_mapTreasureBoxDataName,
                                          (char *)x2_mapEnemyOrderDataName,
                                          (char *)x2_mapSplineDataName,
                                          (char *)x2_mapTra001PxyName,
                                          (char *)x2_mapTra001TxyName,
                                          (char *)x2_mapTra002PxyName,
                                          (char *)x2_mapTra002TxyName,
                                          (char *)x2_mapTra003PxyName,
                                          (char *)x2_mapTra003TxyName,
                                          (char *)x2_mapTra004PxyName,
                                          (char *)x2_mapTra004TxyName,
                                          (char *)x2_mapTre001PxyName,
                                          (char *)x2_mapTre001TxyName,
                                          (char *)x2_mapTre002PxyName,
                                          (char *)x2_mapTre002TxyName,
                                          (char *)x2_mapTre101PxyName,
                                          (char *)x2_mapTre101TxyName,
                                          (char *)x2_mapSavePPxyName,
                                          (char *)x2_mapSavePTxyName,
                                          (char *)x2_mapSaveP2PxyName,
                                          (char *)x2_mapSaveP2TxyName,
                                          (char *)x2_mapEvsPPxyName,
                                          (char *)x2_mapEvsPTxyName,
                                          (char *)x2_mapRetPPxyName,
                                          (char *)x2_mapRetPTxyName,
                                          (char *)x2_mapRetP2PxyName,
                                          (char *)x2_mapRetP2TxyName,
                                          (char *)x2_mapItem001PxyName,
                                          (char *)x2_mapItem001TxyName,
                                          (char *)x2_mapItem002PxyName,
                                          (char *)x2_mapItem002TxyName,
                                          (char *)x2_mapItem101PxyName,
                                          (char *)x2_mapItem101TxyName,
                                          (char *)x2_mapItem102PxyName,
                                          (char *)x2_mapItem102TxyName,
                                          (char *)x2_mapItem103PxyName,
                                          (char *)x2_mapItem103TxyName,
                                          (char *)x2_mapItem003PxyName,
                                          (char *)x2_mapItem003TxyName,
                                          (char *)x2_mapItem004PxyName,
                                          (char *)x2_mapItem004TxyName,
                                          (char *)x2_mapItem005PxyName,
                                          (char *)x2_mapItem005TxyName,
                                          (char *)x2_mapItem006PxyName,
                                          (char *)x2_mapItem006TxyName,
                                          (char *)x2_mapItem007PxyName,
                                          (char *)x2_mapItem007TxyName,
                                          (char *)x2_mapItem008PxyName,
                                          (char *)x2_mapItem008TxyName,
                                          (char *)x2_mapItem009PxyName,
                                          (char *)x2_mapItem009TxyName,
                                          (char *)x2_mapItem010PxyName,
                                          (char *)x2_mapItem010TxyName,
                                          0,
                                          0};
