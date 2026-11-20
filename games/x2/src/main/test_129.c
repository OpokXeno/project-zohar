#include "common.h"
#include "main/xgl_debug_file.h"
#include "main/assert_fail.h"
#include "main/pad.h"
#include "main/xgl_font.h"
#include "main/xgl_cd.h"
#include "main/TiWater.h"
#include "main/xgl_thread.h"
#include "main/test_129.h"
#include "main/glow.h"

/* Opens the .data of this file (0x631140); read by TiWater.c. */
float x2_tiWaterTwoPi = 6.28318548f;

/* Debug test menu layout: entry count, the origin and line height of the list, and the slide offset at rest. */
#define TEST_MENU_ENTRY_COUNT 4
#define TEST_MENU_ORIGIN_X 20
#define TEST_MENU_ORIGIN_Y 20
#define TEST_MENU_LINE_HEIGHT 12
#define TEST_MENU_SLIDE_REST 10
/* Overlay loaded when the menu opens (its name is not known from this file). */
#define TEST_MENU_OVERLAY 98

extern const char x2_testLoadFileDataAssertText[];
extern const char x2_testLoadFileSourceName[];
extern int x2_testMenuFontPrefix;
void testCfEventToolRun(void);

int x2_testMenuFontPrefix = 0x0068C728;
int x2_testMenuUnusedWord0 = 0;
int x2_testMenuUnusedWord1 = 0;

int x2_tiWaterSubCount = 0;

int x2_tiWaterDebugMode = 0;

float x2_tiWaterEffectNum = 0.0f;

float x2_tiWaterCx = 256.0f;

float x2_tiWaterCy = 224.0f;

float x2_tiWaterAlphaType = 0.0f;

float x2_tiWaterAlpha = 63.0f;

float x2_tiWaterFbp = 0.0f;

float x2_tiWaterBlur = 10.0f;

float x2_tiWaterDecrease = 0.0133400001f;

float x2_tiWaterIntVals[4] = {0.0f, 0.0f, 50.0f, 100.0f};

/* Debug test menu: UP and DOWN move the cursor, CIRCLE runs the highlighted entry, SELECT with START leaves it. */
void x2_testMenuRun(void) {
    void (*callbacks[TEST_MENU_ENTRY_COUNT])(void) = {testCfEventToolRun, x2_glowRunScene, x2_tiWaterSceneLoop,
                                                      x2_tiWaterSceneLoop};
    /* JP: てすと (the fourth label)
     * EN: Test */
    const char *labels[TEST_MENU_ENTRY_COUNT] = {"CFEventTool", "GlowTest", "WaterTest", "\xa4\xc6\xa4\xb9\xa4\xc8"};
    int selected;
    int slideOffset;
    unsigned short pressed;
    int i;

    selected = 0;
    slideOffset = TEST_MENU_SLIDE_REST;
    x2_xglCdLoadOverlay(TEST_MENU_OVERLAY);
    for (;;) {
        x2_xglFontDebugPrefixSet(x2_testMenuFontPrefix);
        if ((x2_PadData[0].heldAndPressed & (PAD_SELECT | ((unsigned long long)PAD_START << 16))) ==
            (PAD_SELECT | ((unsigned long long)PAD_START << 16))) {
            break;
        }
        pressed = x2_PadData[0].pressed;
        if (pressed & PAD_UP) {
            selected -= 1;
            slideOffset = 0;
        }
        if (pressed & PAD_DOWN) {
            selected += 1;
            slideOffset = 0;
        }
        if (selected < 0) {
            selected = TEST_MENU_ENTRY_COUNT - 1;
        }
        if (selected >= TEST_MENU_ENTRY_COUNT) {
            selected = 0;
        }
        if (pressed & PAD_CIRCLE) {
            callbacks[selected]();
        }
        for (i = 0; i < TEST_MENU_ENTRY_COUNT; i++) {
            if (selected == i) {
                x2_xglFontDebugPrintf(TEST_MENU_ORIGIN_X - slideOffset, TEST_MENU_ORIGIN_Y + i * TEST_MENU_LINE_HEIGHT,
                                   labels[i]);
            } else {
                x2_xglFontDebugPrintf(TEST_MENU_ORIGIN_X, TEST_MENU_ORIGIN_Y + i * TEST_MENU_LINE_HEIGHT, labels[i]);
            }
        }
        if (slideOffset < TEST_MENU_SLIDE_REST) {
            slideOffset += 2;
        }
        x2_xglSleep();
    }
}

/*
 * Reads the debug file name into the next 16-byte aligned block of the test heap
 * cursor (*bufferCursor) and returns its address, or 0 for an empty file.
 * The NULL check is the assert on pData at ../test.euc.c line 95.
 */
int x2_testLoadFile(int *bufferCursor, const char *name) {
    int buffer;
    int size;

    buffer = 0;
    size = x2_xglDebFileSize(name);
    if (size > 0) {
        buffer = *bufferCursor;
        *bufferCursor = (buffer + size + 0xF) & ~0xF;
        if (buffer == 0) {
            x2_assertFailed(x2_testLoadFileDataAssertText, x2_testLoadFileSourceName, 95);
        }
        /* The test heap keeps its cursor as an address word. */
        x2_xglDebFileRead(name, (void *)buffer);
    }
    return buffer;
}

/* Converts the two-byte Shift-JIS character at first/second in place to EUC-JP: the lead byte is doubled and
 * both bytes are moved into the EUC-JP ranges. Only yg2PathReadTaggedText calls it, for each high-bit character. */
void x2_sjisToEuc(unsigned char *first, unsigned char *second) {
    unsigned int leadDoubled;
    unsigned char trailCode;

    leadDoubled = *first << 1;
    *first = leadDoubled;
    trailCode = *second;
    if (trailCode < 0x9F) {
        if ((leadDoubled & 0xFE) < 0x3F) {
            *first = leadDoubled + 0x9F;
        } else {
            *first = leadDoubled + 0x1F;
        }
        if (*second >= 0x7F) {
            *second = *second + 0x60;
        } else {
            *second = *second + 0x61;
        }
    } else {
        if ((leadDoubled & 0xFE) < 0x3F) {
            *first = leadDoubled + 0xA0;
        } else {
            *first = leadDoubled + 0x20;
        }
        *second = *second + 2;
    }
}

/* Bump pointer of the test heap. */
static int testHeapCursor;

/* Sets the test heap cursor. */
void x2_testHeapSetCursor(int newCursor) {
    testHeapCursor = newCursor;
}

/* Bump allocation: returns the next 16-byte aligned address and moves the cursor past size bytes. */
int x2_testHeapAlloc(int size) {
    int buffer;
    int cursorAfter;

    buffer = (testHeapCursor + 0xF) & ~0xF;
    cursorAfter = buffer + size;
    testHeapCursor = cursorAfter;
    return buffer;
}

const char x2_testLoadFileDataAssertText[8] = "pData";

const char x2_testLoadFileSourceName[16] = "../test.euc.c";

const char x2_tiWaterDebugIntVal4Format[16] = "\015\002IntVal4   %f";

const char x2_tiWaterDebugIntVal3Format[16] = "\015\002IntVal3   %f";

const char x2_tiWaterDebugIntVal2Format[16] = "\015\002IntVal2   %f";

const char x2_tiWaterDebugIntVal1Format[16] = "\015\002IntVal1   %f";

const char x2_tiWaterDebugDecreaseFormat[16] = "\015\002Decrease  %f";

const char x2_tiWaterDebugBlurFormat[16] = "\015\002Blur      %f";

const char x2_tiWaterDebugFbpFormat[16] = "\015\002FBP       %f";

const char x2_tiWaterDebugAlphaFormat[16] = "\015\002Alpha     %f";

const char x2_tiWaterDebugAlphaTypeFormat[16] = "\015\002AlphaType %f";

const char x2_tiWaterDebugCyFormat[16] = "\015\002cy        %f";

const char x2_tiWaterDebugCxFormat[16] = "\015\002cx        %f";

const char x2_tiWaterDebugEffectNumFormat[16] = "\015\002EffectNum %f";

const char *x2_tiWaterDebugLabels[12] = {
    x2_tiWaterDebugEffectNumFormat, x2_tiWaterDebugCxFormat,      x2_tiWaterDebugCyFormat,      x2_tiWaterDebugAlphaTypeFormat,
    x2_tiWaterDebugAlphaFormat,     x2_tiWaterDebugFbpFormat,     x2_tiWaterDebugBlurFormat,    x2_tiWaterDebugDecreaseFormat,
    x2_tiWaterDebugIntVal1Format,   x2_tiWaterDebugIntVal2Format, x2_tiWaterDebugIntVal3Format, x2_tiWaterDebugIntVal4Format,
};

float x2_tiWaterDebugSteps[12] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.01f, 1.0f, 1.0f, 1.0f, 1.0f};

float *x2_tiWaterDebugValues[14] = {
    &x2_tiWaterEffectNum,
    &x2_tiWaterCx,
    &x2_tiWaterCy,
    &x2_tiWaterAlphaType,
    &x2_tiWaterAlpha,
    &x2_tiWaterFbp,
    &x2_tiWaterBlur,
    &x2_tiWaterDecrease,
    &x2_tiWaterIntVals[0],
    &x2_tiWaterIntVals[1],
    &x2_tiWaterIntVals[2],
    &x2_tiWaterIntVals[3],
    0,
    0,
};

unsigned int x2_tiWaterStateTemplate[60] = {
    0,        0,     0,           0x5100000Eu, 32769, 0xD08B4000u, 0x31EEEEEEu, 0xEE535u, 0x31000000u, 1,    78,  0,
    0x71001u, 0,     71,          0,           0,     0,           20,          0,        1,           0,    74,  0,
    0,        0,     76,          0,           0,     0,           6,           0,        128,         128,  128, 0,
    0,        0,     0,           0,           32760, 29175,       0xFFFFFFFFu, 0,        8192,        7168, 0,   0,
    36856,    32759, 0xFFFFFFFFu, 0,           0,     0,           63,          0,        0,           0,    74,  0};
unsigned int x2_tiWaterPerVertexDirection[2] = {0};
unsigned int x2_tiWaterSurfaceGridHeader[4] = {32768, 0x300E4000u, 1298, 0};
unsigned int x2_tiWaterDepthGridHeader[4] = {32768, 0x302E4000u, 1298, 0};
TiWaterSub *x2_tiWaterSubList[66] = {0};
