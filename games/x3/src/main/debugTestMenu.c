#include "common.h"
#include "shared.h"
#include "main/gifState.h"

#include "main/xgl_pad.h"

extern GifStatusBlock x3_gifStatus;
/* Scaffold data without a config name (splat names): the per-mode table of pointer-sized entries, and the
 * word the selected entry is copied into. */
extern void *x3_gifStateEffectDraws[];
void x3_gifStateDrawRadialBlur();
void x3_gifStateDrawRing();
void x3_gifStateDrawCameraQuad();
void x3_gifStateDrawJitterGrid();
void x3_gifStateDrawFadeQuad();
void x3_gifStateDrawNone();
extern void *gifStateModeHook[];

/* Selects effect mode effectMode (0 to 5): the mode hook gets its draw routine, gifStatus records the mode and resets
 * the ratio to 1.0. Other values are ignored. */
void x3_gifStateSetMode(int effectMode) {
    if (effectMode < 6) {
        gifStateModeHook[0] = x3_gifStateEffectDraws[effectMode];
        x3_gifStatus.state = effectMode;
        x3_gifStatus.ratio = 1.0f;
    }
}

/* Clears the mode hook so that no effect draw runs (sdv.c calls it on reset). */
void x3_gifStateClearModeHook(void) {
    gifStateModeHook[0] = 0;
}

/* Empty callback: a menu step that does nothing (debugTestMenuMain runs it before and after a menu entry). */
void x3_gifStateNoOp(void) {}

void x3_eventViewerFileMenu(void);
void x3_movieListScreen(void);
void x3_motionViewerMenuRun(void);
void x3_glowRunScene(void);
void x3_tiWaterSceneLoop(void);
void x3_blendTestMain(void);
void x3_cullingTestMain(void);
void x3_blendNoopStop(void);
void x3_XstAnimTestMain(void);
void x3_scisTestRun(void);
void x3_narrEvCatPictureTest(void);
void x3_gtestAmuroScene(void);
void x3_gtestAmuroTwoScene(void);
void x3_gtestGundamScene(void);
void x3_motionViewerNoOp(void);
void x3_cflLightTestMainLoop(void);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);
void x3_xglFontPrintDirect(const char *text);
void x3_xglFontDebugPrefixSet(int *debugPrefix);
int x3_xglFontLoad(int, int);
extern PadRecord x3_PadData[];
void x3_xglSleep(void);
extern int x3_gifStateTravelAlpha;
extern int *x3_gFontDebugPrefix;

/*
 * Debug test-menu loop: lists the sixteen test scenes, moves the cursor with the d-pad and runs the
 * highlighted one with CIRCLE (0x20); SELECT held with START pressed leaves the loop.
 * The rows BRAVE STORY (blendNoopStop) and MODEL VIEWER (motionViewerNoOp) run empty functions: their
 * labels name programs that are not in this build.
 */
void x3_debugTestMenuMain(void) {
    void (*menuActions[16])(void) = {x3_eventViewerFileMenu, x3_movieListScreen,  x3_motionViewerMenuRun,  x3_glowRunScene,
                                     x3_tiWaterSceneLoop,    x3_blendTestMain,    x3_cullingTestMain,      x3_blendNoopStop,
                                     x3_XstAnimTestMain,     x3_scisTestRun,      x3_narrEvCatPictureTest, x3_gtestAmuroScene,
                                     x3_gtestAmuroTwoScene,  x3_gtestGundamScene, x3_motionViewerNoOp,     x3_cflLightTestMainLoop};
    const char *menuLabels[16] = {
        /* JP: ・ＥＶＥＮＴ　ＶＩＥＷＥＲ
         * EN: - EVENT VIEWER */
        "\xa1\xa6\xa3\xc5\xa3\xd6\xa3\xc5\xa3\xce\xa3\xd4\xa1\xa1\xa3\xd6\xa3\xc9\xa3\xc5\xa3\xd7\xa3\xc5\xa3\xd2" /* ・ＥＶＥＮＴ　ＶＩＥＷＥＲ
                                                                                                                    */
        ,
        /* JP: ・ＭＯＶＩＥ　ＶＩＥＷＥＲ
         * EN: - MOVIE VIEWER */
        "\xa1\xa6\xa3\xcd\xa3\xcf\xa3\xd6\xa3\xc9\xa3\xc5\xa1\xa1\xa3\xd6\xa3\xc9\xa3\xc5\xa3\xd7\xa3\xc5\xa3\xd2" /* ・ＭＯＶＩＥ　ＶＩＥＷＥＲ
                                                                                                                    */
        ,
        /* JP: ・ＭＯＴＩＯＮ　ＶＩＥＷＥＲ
         * EN: - MOTION VIEWER */
        "\xa1\xa6\xa3\xcd\xa3\xcf\xa3\xd4\xa3\xc9\xa3\xcf\xa3\xce\xa1\xa1\xa3\xd6\xa3\xc9\xa3\xc5\xa3\xd7\xa3\xc5\xa3"
        "\xd2" /* ・ＭＯＴＩＯＮ　ＶＩＥＷＥＲ */
        ,
        /* JP: ・ＧＬＯＷ
         * EN: - GLOW */
        "\xa1\xa6\xa3\xc7\xa3\xcc\xa3\xcf\xa3\xd7" /* ・ＧＬＯＷ */,
        /* JP: ・ＷＡＴＥＲ
         * EN: - WATER */
        "\xa1\xa6\xa3\xd7\xa3\xc1\xa3\xd4\xa3\xc5\xa3\xd2" /* ・ＷＡＴＥＲ */,
        /* JP: ・ＢＬＥＮＤ
         * EN: - BLEND */
        "\xa1\xa6\xa3\xc2\xa3\xcc\xa3\xc5\xa3\xce\xa3\xc4" /* ・ＢＬＥＮＤ */,
        /* JP: ・ＣＵＬＬＩＮＧ
         * EN: - CULLING */
        "\xa1\xa6\xa3\xc3\xa3\xd5\xa3\xcc\xa3\xcc\xa3\xc9\xa3\xce\xa3\xc7" /* ・ＣＵＬＬＩＮＧ */,
        /* JP: ・ＢＲＡＶＥ　ＳＴＯＲＹ
         * EN: - BRAVE STORY */
        "\xa1\xa6\xa3\xc2\xa3\xd2\xa3\xc1\xa3\xd6\xa3\xc5\xa1\xa1\xa3\xd3\xa3\xd4\xa3\xcf\xa3\xd2\xa3\xd9" /* ・ＢＲＡＶＥ　ＳＴＯＲＹ
                                                                                                            */
        ,
        /* JP: ・ＸＳＴ　ＡＮＩＭ
         * EN: - XST ANIM */
        "\xa1\xa6\xa3\xd8\xa3\xd3\xa3\xd4\xa1\xa1\xa3\xc1\xa3\xce\xa3\xc9\xa3\xcd" /* ・ＸＳＴ　ＡＮＩＭ */,
        /* JP: ・ＳＣＩＳ
         * EN: - SCIS */
        "\xa1\xa6\xa3\xd3\xa3\xc3\xa3\xc9\xa3\xd3" /* ・ＳＣＩＳ */,
        /* JP: ・ＮＡＲＲ
         * EN: - NARR */
        "\xa1\xa6\xa3\xce\xa3\xc1\xa3\xd2\xa3\xd2" /* ・ＮＡＲＲ */,
        /* JP: ・ＡＭＵＲＯ
         * EN: - AMURO */
        "\xa1\xa6\xa3\xc1\xa3\xcd\xa3\xd5\xa3\xd2\xa3\xcf" /* ・ＡＭＵＲＯ */,
        /* JP: ・ＡＭＵＲＯ２
         * EN: - AMURO 2 */
        "\xa1\xa6\xa3\xc1\xa3\xcd\xa3\xd5\xa3\xd2\xa3\xcf\xa3\xb2" /* ・ＡＭＵＲＯ２ */,
        /* JP: ・ＧＵＮＤＡＭ
         * EN: - GUNDAM */
        "\xa1\xa6\xa3\xc7\xa3\xd5\xa3\xce\xa3\xc4\xa3\xc1\xa3\xcd" /* ・ＧＵＮＤＡＭ */,
        /* JP: ・ＭＯＤＥＬ　ＶＩＥＷＥＲ
         * EN: - MODEL VIEWER */
        "\xa1\xa6\xa3\xcd\xa3\xcf\xa3\xc4\xa3\xc5\xa3\xcc\xa1\xa1\xa3\xd6\xa3\xc9\xa3\xc5\xa3\xd7\xa3\xc5\xa3\xd2" /* ・ＭＯＤＥＬ　ＶＩＥＷＥＲ
                                                                                                                    */
        ,
        /* JP: ・ＣＦ　ＬＩＧＨＴ
         * EN: - CF LIGHT */
        "\xa1\xa6\xa3\xc3\xa3\xc6\xa1\xa1\xa3\xcc\xa3\xc9\xa3\xc7\xa3\xc8\xa3\xd4" /* ・ＣＦ　ＬＩＧＨＴ */
    };
    int selectedIndex;
    int row;
    unsigned short repeatedButtons;

    selectedIndex = 0;
    x3_gifStateNoOp();
    x3_xglFontLoad(1, 0);
    for (;;) {
        x3_xglFontDebugPrefixSet(x3_gFontDebugPrefix);
        if ((x3_PadData[0].heldAndPressed & 0x08000100) == 0x08000100) {
            break;
        }
        repeatedButtons = x3_PadData[0].repeated;
        /* kept: the net-zero -- ++ steps below decide the emitted order (removing them is NOTSTRICT) */
        if (repeatedButtons & PAD_UP) {
            selectedIndex--;
            selectedIndex++;
            selectedIndex--;
        }
        if (repeatedButtons & PAD_DOWN) {
            selectedIndex++;
            selectedIndex--;
            selectedIndex++;
        }
        if (selectedIndex < 0) {
            selectedIndex = 15;
        }
        if (selectedIndex >= 16) {
            selectedIndex = 0;
        }
        if ((x3_PadData[0].pressed & 0x20) && menuActions[selectedIndex] != 0) {
            menuActions[selectedIndex]();
            x3_gifStateNoOp();
        }
        for (row = 0; row < 16; row++) {
            if (selectedIndex == row) {
                x3_xglFontPrint(20, row * 20 + 20, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;");
                x3_xglFontPrintDirect(menuLabels[row]);
            } else {
                x3_xglFontPrint(20, row * 20 + 20, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
                x3_xglFontPrintDirect(menuLabels[row]);
            }
        }
        x3_xglSleep();
    }
}

void *x3_gifStateEffectDraws[16] = {
    x3_gifStateDrawRadialBlur, x3_gifStateDrawRing,     x3_gifStateDrawCameraQuad,
    x3_gifStateDrawJitterGrid, x3_gifStateDrawFadeQuad, x3_gifStateDrawNone,
};

int *x3_gFontDebugPrefix = &x3_gifStateTravelAlpha + 1;
