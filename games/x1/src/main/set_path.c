#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_studio.h"
#include "main/sef.h"
#include "main/data.h"
#include "main/nml_model_set.h"
#include "main/party.h"
#include "main/srs.h"
#include "main/xgl_font.h"
#include "main/xgl_light.h"
#include "main/xgl_render.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "vu0_macro.h"

#define SCAM_TAKE_DEFAULT_RATE 0.1f
#define SCAM_TAKE_DEFAULT_RANGE 2.6f

/* Effect viewer exit chord on PadData.buttons.packed: SELECT held (bit 8 of
 * the held halfword) while START is pressed (bit 11 of the pressed halfword). */
#define EFFECT_VIEWER_EXIT_CHORD 0x08000100

/* Fixed EE RAM areas of the effect viewer. */
#define EFFECT_VIEWER_FILE_LIST_ADDR 0x1000000
#define EFFECT_VIEWER_FILE_LIST_SIZE 0x160000
#define EFFECT_VIEWER_GRIDLEX_ADDR 0x1160000
#define EFFECT_VIEWER_GRIDXTX_ADDR 0x1167200
#define EFFECT_VIEWER_HAMALEX_ADDR 0x1168700
#define EFFECT_VIEWER_HAMAXTX_ADDR 0x116AA00
#define EFFECT_VIEWER_CF_SCRIPT_ADDR 0x1172F00

/* File browser layout (rows on screen, margins). */
#define EFFECT_VIEWER_FILE_ROWS 20
#define EFFECT_VIEWER_FILE_TOP 20
#define EFFECT_VIEWER_FILE_LEFT 8

/* Effect number steps: L1/R1 move by 10, L2/R2 by 50, LEFT/RIGHT by 1. */
#define EFFECT_SELECT_STEP_MEDIUM 10
#define EFFECT_SELECT_STEP_COARSE 50

/* Effect id ranges. */
#define DB_EFFECT_BASE 3041 /* debug "db" effects are numbered from here */
#define DB_EFFECT_MIN 1
#define DB_EFFECT_MAX 30
#define CF_EFFECT_FIRST 601 /* CF effect numbers: 601 .. CF_EFFECT_END - 1 */
#define CF_EFFECT_END 2000
#define EFFECT_WEAPON_BASE 2800 /* weapon effects: 200 ids from here */
#define EFFECT_WEAPON_COUNT 200
#define PLAYER_CHARA_COUNT 32 /* effect charaId 1..32 are player characters */

/* Menu entries returned by debugEffectConfig, in menu_3 order (the
 * ColliTest*Label strings). */
enum EffectViewerMode {
    EFFECT_VIEWER_BATTLE = 0,       /* ColliTestBattleLabel */
    EFFECT_VIEWER_BATTLE_DEBUG = 1, /* ColliTestBattleDebugLabel */
    EFFECT_VIEWER_CF_DEBUG = 2,     /* ColliTestCfDebugLabel */
    EFFECT_VIEWER_DEBUG = 3,        /* ColliTestDebugLabel */
    EFFECT_VIEWER_TITLE = 4         /* ColliTestTitleLabel */
};

/* The effect request block sefCreateEffect reads: the debug viewers fill the
 * actor links with zero and select the effect and its variant. */
typedef struct SetPathEffectParams {
    void *x1_actor;
    void *target;
    void *source;
    unsigned char unmodeled_0c[4];
    short charaId;
    unsigned char unmodeled_12[2];
    short effectId;
    short variant;
    unsigned char unmodeled_18[0x24 - 0x18];
} SetPathEffectParams;

typedef struct SetPathDummyActor {
    unsigned char unmodeled_00[0x50];
    Vector4 rotation;
    Vector4 scale;
    unsigned char unmodeled_70[0x86 - 0x70];
    short enabled;
    unsigned char unmodeled_88[0xa70 - 0x88];
} SetPathDummyActor;

typedef struct SetPathEffectVector {
    float x;
    float y;
    float z;
} SetPathEffectVector;

typedef struct CfSelectState {
    int horizontalOrigin;                                     /* +0x0 */
    int verticalOrigin;                                       /* +0x4 */
    int visibleRows;                                          /* +0x8 */
    int phase;                                                /* +0xc */
    char basePath[256];                                       /* +0x10 */
    char *listBuffer;                                         /* +0x110 */
    int listSize;                                             /* +0x114 */
    void (*printFunc)(int x, int y, const char *format, ...); /* +0x118 */
    /* +0x11c: the selected entry's path, filled by xglCdFileSelect and
     * handed to setPath() by execFileSelect; its extent past this offset
     * is unmodeled. */
    char selectedPath[1];
    unsigned char unmodeled_11d[0x268 - 0x11d];
} CfSelectState;

/* 0x68-byte controller record; PadData[2] holds one per pad. */
typedef struct PadDataMenuLayout {
    u8 unmodeled_00[0x28];
    /* debugEffectConfig and debugCfSelect test the +0x28 doubleword as
     * one packed mask, then read its +0x2a and +0x2c halfwords separately. */
    union {
        u64 packed;
        struct {
            u16 held;
            u16 pressed;
            u16 repeat;
            u16 released;
        } halfwords;
    } buttons;
    u8 unmodeled_30[0x68 - 0x30];
} PadDataMenuLayout;

typedef struct SetPathClearEnv {
    unsigned char unmodeled_00[0x20];
    unsigned int color_r;
    unsigned int color_g;
    unsigned int color_b;
    unsigned int color_a;
    unsigned char unmodeled_30[0x30];
} SetPathClearEnv;

/* The studio camera as SinitCamera writes it. */
typedef struct SetPathCamera {
    unsigned char unmodeled_00[0xd0];
    Vector4 position;
    unsigned char unmodeled_e0[0x20];
    Vector4 target;
    Vector4 unmodeled_110;
    Vector4 up;
    unsigned char unmodeled_130[0x4d0 - 0x130];
} SetPathCamera;

extern s16 x1__sdrawFloor;
extern const char x1_nowLoadingText[];
extern const char x1_pressConfirmToStartText[];
extern const char x1_enemyZSelectFormat[];
extern const char x1_comboEnemyEffectSelectText[];
char x1_pauseText[];
char x1_enemySelectFormat[];
char x1_senLexName[];
char x1_senXtxName[];
extern PadDataMenuLayout x1_PadData[2];
const char x1_cfEffectSelectText[];
const char x1_hamaLexName[];
const char x1_hamaXtxName[];
extern Matrix4 x1__defMatLcMod[];
extern Matrix4 x1__defMatLn[];
extern const char x1_debugVersionFormat[16];
extern const char x1_buildDateText[16];
extern const char x1_buildTimeText[16];
extern const char x1_setPathDebugCursorText[];
extern SetPathClearEnv x1_ClearEnv;
extern const char x1_debugDbSelectFormat[];
extern const char x1_effectSelectionText[];

extern const char x1_setPathLoadingText[];

extern char x1_ColliTestTitleLabel[16];
extern char x1_ColliTestBattleLabel[16];
extern char x1_ColliTestCfDebugLabel[16];
extern char x1_ColliTestBattleDebugLabel[24];
extern char x1_ColliTestDebugLabel[16];

extern void x1_sefLoadEffect(int effect, int variant);
static void dummyMapLoad(void);
extern void x1_sefCreateEffect(SetPathEffectParams *params);
extern unsigned int strlen(const char *string);
static void splitName(char *filename, char *path, char *name);
void x1_srsSetViewPath(char *path);
extern int x1_xglCdFileSelect(CfSelectState *state);
extern void x1_MBattleExec(void);
extern int sprintf(char *destination, const char *format, ...);
extern char *x1_srsGetEsdData2(int index);
extern void x1_MCamTakeControl(void);
extern void x1_MCamSet(int kind, float *params);
extern void x1_MCamStoreParams(void);
extern void *memset(void *destination, int value, unsigned int count);
extern void x1_debugBattleConfig(void);
extern void x1_battleProc(void);
extern void x1_dataMapLoad(int level);
extern void x1_mapInit(int level);
extern int x1_srsFileLoad(void *buffer, const char *name, int mode);
extern int x1_dataCdSync(void);
extern void x1_mapDisp(int level);
extern void x1_nmlModelEntry(int entry);
extern int x1_sefCheckLoad(void);
extern StudioLight *x1_xglStudioGetLight2(void);
extern void x1_initFileSelect(void);
extern void x1_entryFirstInit(void);
extern void x1_MCamReleaseControl(void);
static void seffectDebugBattle(void);
static void seffectDebugCf(void);
static void seffectDebugDb(void);
extern void x1_sefInitEffectBattle(void);
static void dummyMapDraw(void);
extern void x1_xglStudioGetCamera(SetPathCamera **camera, int index);
extern void x1_SinitCamera(void);
static int debugEnemySelect(void);
extern int x1_srsEftNo2WeaponID(int effect);
extern void x1_sefSetupPlayer(int charaId, int weaponId, int setupParam1, int setupParam2);
extern void x1_sefSetupEnemy(int charaId);
extern void x1_sefHitEffect(void);

static char *cfScript;

static char basepath[23];

static int cur_6;

static SchedulerState *handle_9;

static Vector4 point_10;

static Vector4 angle_11;

/* Initialized storage, in the original .sdata/.data order. */
static char *filelist;

static char *gridlexTop;

static char *gridxtxTop;

static char *hamalexTop;

static char *hamaxtxTop;

static s16 loaded;

static s16 mapdisp;

static s16 casdisp;

static s16 tgtdisp;

s16 x1__debugPause;

static int cur_7;

static Vector4 pos_14;

static Vector4 caspos_15;

static Vector4 tgtpos_16;

static Vector4 scale_17;

static int cur_2;

static int menumax_4;

static char *menu_3[5];

static int sftMode;

static int cur_5;

static char basepath[23] = "host0:/home/xeno/work/";

static char *menu_3[5] = {x1_ColliTestBattleLabel, x1_ColliTestBattleDebugLabel, x1_ColliTestCfDebugLabel, x1_ColliTestDebugLabel,
                          x1_ColliTestTitleLabel};

static Vector4 point_10 = {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 0.0f};

static Vector4 angle_11 = {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 0.0f};

static Vector4 pos_14 = {0.0f, 0.0f, 0.0f, 1.0f};

static Vector4 caspos_15 = {0.0f, 0.0f, 0.0f, 1.0f};

static Vector4 tgtpos_16 = {0.0f, 0.0f, -4.0f, 1.0f};

static Vector4 scale_17 = {0.1f, 0.1f, 0.1f, 1.0f};

static char path_0[0x80];

static char name_1[0x40];

static SetPathEffectParams prm_8;

static SetPathDummyActor dmyActor_12 __attribute__((aligned(16)));

static SetPathEffectParams prm_13;

static CfSelectState cfs;

/*
 * Splits filename at its last '/': the directory part, including the slash,
 * goes to path and the remaining file name goes to name.
 */
static void splitName(char *filename, char *path, char *name) {
    int len;
    int slash;
    int i;
    int nameLen;

    len = strlen(filename);
    slash = 0;
    for (i = len; i >= 0; i--) {
        if (filename[i] == '/') {
            slash = i;
            break;
        }
    }

    for (i = 0; i <= slash; i++) {
        path[i] = filename[i];
    }
    path[slash + 1] = 0;

    nameLen = 0;
    for (i = slash + 1; i <= len; i++) {
        name[nameLen] = filename[i];
        nameLen++;
    }
    name[nameLen] = 0;
}

void x1_setPath(char *filename) {
    splitName(filename, path_0, name_1);
    x1_srsSetViewPath(path_0);
}

/* Sets up the file selector state and the EE RAM buffers of the viewer. Does nothing once the file list is set. */
void x1_initFileSelect(void) {
    char **directorySlot = &filelist;

    if (*directorySlot != 0)
        return;
    {
        CfSelectState *selector = &cfs;
        int *visibleRowLimit = &selector->visibleRows;
        char *gridxtxStart = (char *)EFFECT_VIEWER_GRIDXTX_ADDR;
        unsigned int gridlexAddress = EFFECT_VIEWER_GRIDLEX_ADDR;
        char **resourceSlot = &gridlexTop;

        selector->verticalOrigin = EFFECT_VIEWER_FILE_TOP;
        selector->phase = 0;
        *resourceSlot = (char *)gridlexAddress;
        resourceSlot = &gridxtxTop;
        *resourceSlot = gridxtxStart;
        resourceSlot = &hamalexTop;
        *resourceSlot = (char *)EFFECT_VIEWER_HAMALEX_ADDR;
        resourceSlot = &hamaxtxTop;
        *resourceSlot = (char *)EFFECT_VIEWER_HAMAXTX_ADDR;
        resourceSlot = &cfScript;
        *resourceSlot = (char *)EFFECT_VIEWER_CF_SCRIPT_ADDR;
        *directorySlot = (char *)EFFECT_VIEWER_FILE_LIST_ADDR;
        selector->horizontalOrigin = EFFECT_VIEWER_FILE_LEFT;
        *visibleRowLimit = EFFECT_VIEWER_FILE_ROWS;
        strcpy(selector->basePath, basepath);
        selector->listBuffer = *directorySlot;
        selector->listSize = EFFECT_VIEWER_FILE_LIST_SIZE;
        selector->printFunc = x1_xglFontDebugPrintf;
    }
}

/* Runs the file selector until a file is chosen. Stores the path with setPath and returns 1 or 2. */
int x1_execFileSelect(void) {
    int result;

    for (;;) {
        x1_xglRenderClearFrame();
        result = x1_xglCdFileSelect(&cfs);
        switch (result) {
        case 0: break;
        case 1: x1_setPath(cfs.selectedPath); return 1;
        case 2: x1_setPath(cfs.selectedPath); return 2;
        }
        x1_xglSleep();
    }
}

/* Runs one effect frame. START toggles the debug pause; while paused, the effect runs only with SELECT held. */
static void sdbExecEffect(void) {
    PadDataMenuLayout *pad = &x1_PadData[0];
    u16 toggled;
    u16 debugPaused;

    if (pad->buttons.halfwords.pressed & PAD_START) {
        toggled = (x1__debugPause == 0);
        x1__debugPause = toggled;
        debugPaused = toggled;
    } else {
        debugPaused = x1__debugPause;
    }

    if (debugPaused == 0 || (pad->buttons.halfwords.repeat & PAD_SELECT)) {
        x1_sefExecEffect();
    } else {
        x1_xglFontDebugPrintf(0x10, 0x18, x1_pauseText);
    }

    X1_OVERLAY_CALL(1, x1_MBattleExec)();
    x1_xglSoundStreamMain();
}

void x1_sdbDebugCamera(void) {}

/* Prints count labels from list at x + 8, one line every dy pixels from y. */
static void sdebufPrintMenu(int x, int y, int dy, char **list, int count) {
    char **x1_cursor;
    char *label;
    int printY;
    int lineY;
    int lineX;
    int remaining;
    int step;

    step = dy;
    if (count > 0) {
        lineX = x + 8;
        x1_cursor = list;
        lineY = y;
        remaining = count;
        do {
            label = *x1_cursor;
            x1_cursor++;
            printY = lineY;
            lineY += step;
            remaining--;
            x1_xglFontDebugPrintf(lineX, printY, label);
        } while (remaining != 0);
    }
}

/* Shows the debug mode menu. Returns the chosen index, or -1 when the exit chord is pressed. */
static int debugEffectConfig(void) {
    PadDataMenuLayout *pad = &x1_PadData[0];
    char versionText[0x100];
    int lineSpacing = 0x10;
    int pressed;

    while (1) {
        x1_xglRenderClearFrame();
        sprintf(versionText, x1_debugVersionFormat, x1_buildDateText, x1_buildTimeText);
        x1_xglFontDebugPrintf(0x10, 0x10, versionText);
        x1_xglFontDebugPrintf(0x10, cur_2 * lineSpacing + 0x1c, x1_setPathDebugCursorText);
        sdebufPrintMenu(0x10, 0x10, 0x10, menu_3, menumax_4);

        if ((pad->buttons.packed & EFFECT_VIEWER_EXIT_CHORD) == EFFECT_VIEWER_EXIT_CHORD) {
            cur_2 = -1;
            break;
        }

        pressed = pad->buttons.halfwords.pressed;
        if (pressed & PAD_UP) {
            cur_2 = cur_2 - 1;
        }
        if (pressed & PAD_DOWN) {
            cur_2++;
        }
        if (cur_2 < 0) {
            cur_2 = menumax_4 - 1;
        }
        if (cur_2 >= menumax_4) {
            cur_2 = 0;
        }
        if (pressed & PAD_CIRCLE) {
            break;
        }
        x1_xglSleep();
    }

    x1_xglSleep();
    x1_xglRenderClearFrame();
    return cur_2;
}

/* Shows the db effect selector. Returns the chosen number (1..30), or -1 on exit. */
static int debugEffectSelect(void) {
    char text[0x100];
    u16 repeat;

    while (1) {
        x1_xglRenderClearFrame();
        sprintf(text, x1_debugDbSelectFormat, cur_5 / 10, cur_5 % 10, cur_5);
        x1_xglFontDebugPrintf(0x10, 0x10, x1_effectSelectionText);
        x1_xglFontDebugPrintf(0x10, 0x20, text);
        if ((x1_PadData[0].buttons.packed & EFFECT_VIEWER_EXIT_CHORD) == EFFECT_VIEWER_EXIT_CHORD) {
            cur_5 = -1;
            break;
        }
        repeat = x1_PadData[0].buttons.halfwords.repeat;
        if (repeat & PAD_L1)
            cur_5 -= EFFECT_SELECT_STEP_MEDIUM;
        if (repeat & PAD_L2)
            cur_5 -= EFFECT_SELECT_STEP_COARSE;
        if (repeat & PAD_LEFT)
            cur_5--;
        if (repeat & PAD_R2)
            cur_5 += EFFECT_SELECT_STEP_COARSE;
        if (repeat & PAD_R1)
            cur_5 += EFFECT_SELECT_STEP_MEDIUM;
        if (repeat & PAD_RIGHT)
            cur_5++;
        if (cur_5 < DB_EFFECT_MIN)
            cur_5 = DB_EFFECT_MAX;
        if (cur_5 >= DB_EFFECT_MAX + 1)
            cur_5 = DB_EFFECT_MIN;
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_CIRCLE)
            break;
        x1_xglSleep();
    }
    x1_xglSleep();
    x1_xglRenderClearFrame();
    return cur_5;
}

/* Shows the combo and enemy effect selector. Returns the chosen number, or -1 on exit. */
static int debugEnemySelect(void) {
    char text[0x100];
    char *esd;
    int previous;
    u16 repeat;

    while (1) {
        x1_xglRenderClearFrame();
        if ((unsigned int)(cur_6 - 2900) < 99) {
            esd = x1_srsGetEsdData2(cur_6 - 100);
            if (esd != 0 && *esd != 0) {
                sprintf(text, x1_enemyZSelectFormat, esd, cur_6);
            } else {
                sprintf(text, x1_enemySelectFormat, esd, cur_6);
            }
        } else {
            esd = x1_srsGetEsdData2(cur_6);
            sprintf(text, x1_enemySelectFormat, esd, cur_6);
        }
        x1_xglFontDebugPrintf(0x10, 0x10, x1_comboEnemyEffectSelectText);
        x1_xglFontDebugPrintf(0x10, 0x20, text);
        if ((x1_PadData[0].buttons.packed & EFFECT_VIEWER_EXIT_CHORD) == EFFECT_VIEWER_EXIT_CHORD) {
            cur_6 = -1;
            break;
        }
        previous = cur_6;
        repeat = x1_PadData[0].buttons.halfwords.repeat;
        if (repeat & PAD_L1)
            cur_6 -= EFFECT_SELECT_STEP_MEDIUM;
        if (repeat & PAD_L2)
            cur_6 -= EFFECT_SELECT_STEP_COARSE;
        if (repeat & PAD_LEFT)
            cur_6--;
        if (repeat & PAD_R2)
            cur_6 += EFFECT_SELECT_STEP_COARSE;
        if (repeat & PAD_R1)
            cur_6 += EFFECT_SELECT_STEP_MEDIUM;
        if (repeat & PAD_RIGHT)
            cur_6++;
        if (cur_6 <= 0) {
            cur_6 = 2998;
        } else if (cur_6 >= 600 && cur_6 <= 2000) {
            if (cur_6 < previous) {
                cur_6 = 599;
            } else {
                cur_6 = 2001;
            }
        } else if (cur_6 >= 2999) {
            cur_6 = 1;
        }
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_CIRCLE)
            break;
        x1_xglSleep();
    }
    x1_xglSleep();
    x1_xglRenderClearFrame();
    return cur_6;
}

/* Shows the CF effect selector. Returns the chosen effect number, or -1 on exit. */
static int debugCfSelect(void) {
    char text[0x100];
    u16 repeat;
    char *esd;

    for (;;) {
        esd = x1_srsGetEsdData2(cur_7);
        x1_xglRenderClearFrame();
        sprintf(text, x1_enemySelectFormat, esd, cur_7);
        x1_xglFontDebugPrintf(0x10, 0x10, x1_cfEffectSelectText);
        x1_xglFontDebugPrintf(0x10, 0x20, text);
        if ((x1_PadData[0].buttons.packed & EFFECT_VIEWER_EXIT_CHORD) == EFFECT_VIEWER_EXIT_CHORD) {
            cur_7 = -1;
            break;
        }
        repeat = x1_PadData[0].buttons.halfwords.repeat;
        if (repeat & PAD_L1)
            cur_7 -= EFFECT_SELECT_STEP_MEDIUM;
        if (repeat & PAD_L2)
            cur_7 -= EFFECT_SELECT_STEP_COARSE;
        if (repeat & PAD_LEFT)
            cur_7--;
        if (repeat & PAD_R2)
            cur_7 += EFFECT_SELECT_STEP_COARSE;
        if (repeat & PAD_R1)
            cur_7 += EFFECT_SELECT_STEP_MEDIUM;
        if (repeat & PAD_RIGHT)
            cur_7++;
        if (cur_7 < CF_EFFECT_FIRST)
            cur_7 = CF_EFFECT_END - 1;
        if (cur_7 >= CF_EFFECT_END)
            cur_7 = CF_EFFECT_FIRST;
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_CIRCLE)
            break;
        x1_xglSleep();
    }
    x1_xglSleep();
    x1_xglRenderClearFrame();
    return cur_7;
}

/* Fills three camera take parameter blocks and runs each through func_A31920. */
static void SCamTake(void) {
    float params[44];

    X1_OVERLAY_CALL(1, x1_MCamTakeControl)();
    memset(params, 0, sizeof(params));
    params[0] = 0.0f;
    params[4] = SCAM_TAKE_DEFAULT_RATE;
    params[5] = SCAM_TAKE_DEFAULT_RANGE;
    params[6] = 5.0f;
    params[7] = 1.0f;
    X1_OVERLAY_CALL(1, x1_MCamSet)(0, params);

    params[4] = 0.0f;
    params[5] = 2.0f;
    params[6] = 0.0f;
    params[7] = 1.0f;
    X1_OVERLAY_CALL(1, x1_MCamSet)(1, params);

    params[41] = 40.0f;
    X1_OVERLAY_CALL(1, x1_MCamSet)(3, params);

    X1_OVERLAY_CALL(1, x1_MCamStoreParams)();
}

/* Resets the studio camera position, target and up vector, and the default studio light. */
void x1_SinitCamera(void) {
    SetPathCamera *camera;
    SetPathCamera *view;
    StudioLight *light;
    float focus = 1.4898003f;
    float lookHeight = 9.9308424f;

    x1_xglStudioChange(0);
    x1_xglStudioGetCamera(&camera, 0);
    view = camera;
    view->up.y = 1.0f;
    view->up.z = 0.0f;
    view->position.z = 4.87f;
    view->up.w = 1.0f;
    view->target.x = focus;
    view->target.y = lookHeight;
    view->position.w = 1.0f;
    view->position.x = 0.435f;
    view->position.y = 2.0f;
    view->up.x = 0.0f;
    x1_xglStudioGetLight(&light);
    x1_xglLightSetDefault(light);
}

/* Battle debug loop. Each frame tops up item box 0x15 to 99 and runs the battle debug helpers. Does not return. */
static void sbattleDebug(void) {
    int i;

    filelist = 0;
    loaded = 0;
    x1_PartyDataInit2();

    for (;;) {
        x1_xglRenderClearFrame();
        i = 0;
        X1_OVERLAY_CALL(1, x1_debugBattleConfig)();
        while (i < 0x63) {
            i++;
            if (x1_dataItmBoxChk(0x15) >= 0x63) {
                break;
            }
            x1_dataItmBoxInc(0x15);
        }
        X1_OVERLAY_CALL(1, x1_battleProc)();
    }
}

/* Runs the db effect viewer for the selected number until the exit chord. */
static void seffectDebugDb(void) {
    int effect;

    x1_SinitCamera();
    effect = debugEffectSelect();
    if (effect < 0) {
        x1__sdrawFloor = 0;
        x1_sresFreeReloaderMemory(1);
        x1_xglSleep();
        return;
    }

    x1_sefInitEffectBattle();
    effect += DB_EFFECT_BASE;
    dummyMapLoad();
    x1_sefLoadEffect(effect, 1);
    prm_8.x1_actor = 0;
    prm_8.target = 0;
    prm_8.effectId = effect;

    while ((x1_PadData[0].buttons.packed & EFFECT_VIEWER_EXIT_CHORD) != EFFECT_VIEWER_EXIT_CHORD) {
        x1_xglRenderClearFrame();
        if (x1_sefCheckLoad() == 0) {
            x1_xglFontDebugPrintf(8, 8, x1_pressConfirmToStartText);
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_CIRCLE) {
                x1_sefCreateEffect(&prm_8);
            }
            x1__sdrawFloor = 1;
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_L1) {
                casdisp = (casdisp == 0);
            }
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_L2) {
                tgtdisp = (tgtdisp == 0);
            }
            dummyMapDraw();
            sdbExecEffect();
        } else {
            x1_xglFontDebugPrintf(0x10, 0x10, x1_nowLoadingText);
        }
        x1_xglSleep();
    }

    x1__sdrawFloor = 0;
    x1_sresFreeReloaderMemory(1);
}

/* Runs the CF effect viewer for the selected effect until the exit chord. */
static void seffectDebugCf(void) {
    int effect;

    x1_SinitCamera();
    effect = debugCfSelect();
    if (effect < 0) {
        x1_xglSleep();
        x1_xglRenderClearFrame();
        return;
    }

    handle_9 = 0;
    /* Dummy actor at unit scale. */
    memset(&dmyActor_12, 0, sizeof(dmyActor_12));
    Vu0SetOrigin(&dmyActor_12.scale);
    dmyActor_12.scale.x = 1.0f;
    dmyActor_12.scale.w = 1.0f;
    dmyActor_12.scale.z = 1.0f;
    dmyActor_12.scale.y = 1.0f;
    dmyActor_12.rotation.w = 1.0f;
    dmyActor_12.enabled = 1;
    x1_xglSleep();
    x1_xglRenderClearFrame();
    x1_sefInitEffectCf();
    dummyMapLoad();
    x1_sefLoadEffectCf((int)cfScript, effect);

    /* Frame loop: CIRCLE starts the effect, SQUARE kills it, the other buttons toggle the displays. */
    while ((x1_PadData[0].buttons.packed & EFFECT_VIEWER_EXIT_CHORD) != EFFECT_VIEWER_EXIT_CHORD) {
        x1_xglRenderClearFrame();
        if (x1_sefCheckLoad() == 0) {
            x1_xglFontDebugPrintf(8, 8, x1_pressConfirmToStartText);
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_CIRCLE) {
                handle_9 = x1_sefCreateEffectCf(effect, &point_10, &angle_11);
            }
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_SQUARE) {
                x1_sefKillEffect(effect);
            }
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_R1) {
                mapdisp = (mapdisp == 0);
            }
            if (x1_PadData[0].buttons.halfwords.repeat & PAD_R2) {
                if (handle_9 != 0) {
                    handle_9->display = (handle_9->display == 0);
                }
            }
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_L1) {
                casdisp = (casdisp == 0);
            }
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_L2) {
                tgtdisp = (tgtdisp == 0);
            }
            x1__sdrawFloor = 1;
            dummyMapDraw();
            sdbExecEffect();
        } else {
            x1_xglFontDebugPrintf(0x10, 0x10, x1_nowLoadingText);
        }
        x1_xglSleep();
    }

    x1__sdrawFloor = 0;
    x1_sefDestroyEffectCf();
}

/* Runs the battle effect viewer for the selected number until the exit chord. */
static void seffectDebugBattle(void) {
    int effect;
    struct {
        int kind;
        int variant;
    } eftInfo;
    int weapon;

    eftInfo.kind = 0;
    x1_SinitCamera();
    effect = debugEnemySelect();
    if (effect < 0) {
        x1__sdrawFloor = 0;
        x1_sefDestroyEffectCf();
        x1_xglSleep();
        return;
    }

    x1_xglSleep();
    x1_xglRenderClearFrame();
    x1_sefInitEffectBattle();
    dummyMapLoad();
    x1_srsAnalyzeEftNo(effect, &eftInfo.kind, &eftInfo.variant);
    /* Set up the player or enemy model for the selected kind, then wait for loading. */
    if (eftInfo.kind > 0) {
        weapon = 0;
        if ((unsigned int)(effect - EFFECT_WEAPON_BASE) < EFFECT_WEAPON_COUNT) {
            weapon = x1_srsEftNo2WeaponID(effect);
            eftInfo.kind = 17;
        }
        if ((unsigned int)(eftInfo.kind - 1) < PLAYER_CHARA_COUNT) {
            x1_sefSetupPlayer(eftInfo.kind, weapon, 0, 0);
        } else if (eftInfo.kind > PLAYER_CHARA_COUNT) {
            x1_sefSetupEnemy(eftInfo.kind);
        }
        x1_sefSetupEffect();
        while (x1_sefCheckLoad() != 0) {
            x1_xglRenderClearFrame();
            x1_xglFontDebugPrintf(8, 8, x1_setPathLoadingText);
            x1_xglSleep();
        }
    }

    /* Fill the effect request block for the selected effect. */
    memset(&prm_13, 0, sizeof(prm_13));
    prm_13.x1_actor = 0;
    prm_13.charaId = (u16)eftInfo.kind;
    prm_13.target = 0;
    prm_13.effectId = effect;
    prm_13.source = 0;
    prm_13.variant = 1;
    if ((u16)(effect - 2027) < 3) {
        prm_13.charaId = 2;
    }
    if ((u16)(prm_13.effectId - 2040) < 2) {
        prm_13.charaId = 1;
    }
    x1_sefLoadEffect(effect, prm_13.charaId);

    /* Frame loop: CIRCLE creates the effect and CROSS runs the hit effect. */
    while ((x1_PadData[0].buttons.packed & EFFECT_VIEWER_EXIT_CHORD) != EFFECT_VIEWER_EXIT_CHORD) {
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_R1) {
            mapdisp = (mapdisp == 0);
        }
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_L1) {
            casdisp = (casdisp == 0);
        }
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_L2) {
            tgtdisp = (tgtdisp == 0);
        }
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_TRIANGLE) {
            SCamTake();
        }
        if (x1_PadData[0].buttons.halfwords.pressed & PAD_SQUARE) {
            X1_OVERLAY_CALL(1, x1_MCamReleaseControl)();
        }
        x1_xglRenderClearFrame();
        x1__sdrawFloor = 1;
        if (x1_sefCheckLoad() == 0) {
            x1_xglFontDebugPrintf(8, 8, x1_pressConfirmToStartText);
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_CIRCLE) {
                x1_sefCreateEffect(&prm_13);
            }
            if (x1_PadData[0].buttons.halfwords.pressed & PAD_CROSS) {
                x1_sefHitEffect();
            }
            dummyMapDraw();
            sdbExecEffect();
        } else {
            x1_xglFontDebugPrintf(0x10, 0x10, x1_nowLoadingText);
        }
        x1_xglSleep();
    }

    x1__sdrawFloor = 0;
    x1_sefDestroyEffectCf();
}

/* Loads the dummy map resources once. */
static void dummyMapLoad(void) {
    if (loaded == 0) {
        X1_OVERLAY_CALL(1, x1_mapInit)(10);
        X1_OVERLAY_CALL(1, x1_dataMapLoad)(10);
        x1_srsFileLoad(gridlexTop, x1_senLexName, 1);
        x1_srsFileLoad(gridxtxTop, x1_senXtxName, 1);
        x1_srsFileLoad(hamalexTop, x1_hamaLexName, 1);
        x1_srsFileLoad(hamaxtxTop, x1_hamaXtxName, 1);
        loaded = 1;
    }
}

/* Draws the dummy map models whose display flags are set. Does nothing until the map is loaded. */
static void dummyMapDraw(void) {
    Matrix4 sp0;
    StudioLight *light;

    if (X1_OVERLAY_CALL(1, x1_dataCdSync)() != 0) {
        return;
    }
    if (x1_sefCheckLoad() != 0) {
        return;
    }
    if (loaded == 0) {
        return;
    }

    light = x1_xglStudioGetLight2();
    x1_xglLightSetDefault(light);
    x1_xglLightCalcMatrix(light);

    if (mapdisp != 0) {
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&pos_14.x);
        x1_xglMatrixStackSave(sp0);
        X1_OVERLAY_CALL(1, x1_mapDisp)(10);
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&pos_14.x);
        x1_xglMatrixStackScale(&scale_17.x);
        x1_xglMatrixStackSave(sp0);
        x1_nmlModelSetTexture(gridxtxTop);
        x1_nmlModelSetPlace(&sp0);
        x1_nmlModelSetLight(x1__defMatLcMod, x1__defMatLn);
        x1_nmlModelEntry((int)gridlexTop);
    }
    if (casdisp != 0) {
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&caspos_15.x);
        x1_xglMatrixStackScale(&scale_17.x);
        x1_xglMatrixStackSave(sp0);
        x1_nmlModelSetTexture(hamaxtxTop);
        x1_nmlModelSetPlace(&sp0);
        x1_nmlModelSetLight(x1__defMatLcMod, x1__defMatLn);
        x1_nmlModelEntry((int)hamalexTop);
    }
    if (tgtdisp != 0) {
        x1_xglMatrixStackUnit();
        x1_xglMatrixStackTrans(&tgtpos_16.x);
        x1_xglMatrixStackScale(&scale_17.x);
        x1_xglMatrixStackSave(sp0);
        x1_nmlModelSetTexture(hamaxtxTop);
        x1_nmlModelSetPlace(&sp0);
        x1_nmlModelEntry((int)hamalexTop);
    }
}

/* Effect viewer entry point. Runs the file selector, mode menu and chosen viewer until the title mode is picked. */
void x1_SimajiriTest(void) {
    x1__debugPause = 0;
    filelist = 0;
    loaded = 0;
    x1_xglRenderClearFrame();
    x1_ClearEnv.color_r = 0;
    x1_ClearEnv.color_g = 4;
    x1_ClearEnv.color_b = 12;
    x1_ClearEnv.color_a = 0;
    x1_srsSetLoadMode(1);

    for (;;) {
        x1_xglSleep();
        x1_xglRenderClearFrame();
        x1_initFileSelect();
        x1_execFileSelect();
        x1_xglSleep();
        x1_xglRenderClearFrame();
        X1_OVERLAY_CALL(1, x1_entryFirstInit)();
        sftMode = debugEffectConfig();
        if (sftMode < 0) {
            x1_sefDestroyEffect();
            x1_xglSleep();
            x1_xglRenderClearFrame();
            return;
        }
        x1_xglSleep();
        x1_xglRenderClearFrame();
        if (sftMode == EFFECT_VIEWER_BATTLE) {
            sbattleDebug();
        } else if (sftMode == EFFECT_VIEWER_BATTLE_DEBUG) {
            seffectDebugBattle();
        } else if (sftMode == EFFECT_VIEWER_CF_DEBUG) {
            seffectDebugCf();
        } else if (sftMode == EFFECT_VIEWER_DEBUG) {
            seffectDebugDb();
        }
        X1_OVERLAY_CALL(1, x1_MCamReleaseControl)();
        x1_sefDestroyEffect();
        x1_xglRenderClearFrame();
        if (sftMode == EFFECT_VIEWER_TITLE)
            return;
    }
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
const char x1_debugVersionFormat[16] = "ver: %s %s";

const char x1_buildDateText[16] = "Sep  5 2002";

const char x1_buildTimeText[16] = "12:51:35";

const char x1_debugDbSelectFormat[16] = "db%d%d : %d";

/* JP: エフェクト選択\n
 * EN: Effect selection\n */
const char x1_effectSelectionText[16] = "\245\250\245\325\245\247\245\257\245\310\301\252\302\362\n";

const char x1_enemyZSelectFormat[16] = "%sz : %d";

/* JP: コンボ＆雑魚敵領域テスト用のエフェクト選択
 * EN: Effect selection for combo and regular enemy region tests */
const char x1_comboEnemyEffectSelectText[48] =
    "\245\263\245\363\245\334\241\365\273\250\265\373\305\250\316\316\260\350\245\306\245\271\245\310\315\321\244\316"
    "\245\250\245\325\245\247\245\257\245\310\301\252\302\362";

/* JP: ＣＦ領域テスト用のエフェクト選択
 * EN: Effect selection for CF region tests */
const char x1_cfEffectSelectText[40] = "\xA3\xC3\xA3\xC6\xCE\xCE\xB0\xE8\xA5\xC6\xA5\xB9\xA5\xC8\xCD\xD1"
                                    "\xA4\xCE\xA5\xA8\xA5\xD5\xA5\xA7\xA5\xAF\xA5\xC8\xC1\xAA\xC2\xF2";

/* JP: 決定ボタンを押すとエフェクト起動\n
 * EN: Press the confirm button to start the effect.\n */
const char x1_pressConfirmToStartText[40] = "\267\350\304\352\245\334\245\277\245\363\244\362\262\241\244\271\244\310\245"
                                         "\250\245\325\245\247\245\257\245\310\265\257\306\260\n";

/* JP: Now Loading…\n
 * EN: Now Loading...\n */
const char x1_nowLoadingText[16] = "Now Loading\241\304\n";

/* JP: ロード中\n
 * EN: Loading\n */
const char x1_setPathLoadingText[16] = "\245\355\241\274\245\311\303\346\n";

const char x1_hamaLexName[16] = "hama.lex";

const char x1_hamaXtxName[24] = "hama.xtx";

static char *filelist = 0;

static char *gridlexTop = 0;

static char *gridxtxTop = 0;

static char *hamalexTop = 0;

static char *hamaxtxTop = 0;

static char *cfScript = 0;

static s16 loaded = 0;

static s16 mapdisp = 1;

static s16 casdisp = 0;

static s16 tgtdisp = 0;

static int sftMode = 0;

s16 x1__sdrawFloor = 0;

s16 x1__debugPause = 0;

char x1_pauseText[8] = "PAUSE";

static int cur_2 = 0;

static int menumax_4 = 5;

const char x1_setPathDebugCursorText[4] = ">";

static int cur_5 = 1;

static int cur_6 = 1;

char x1_enemySelectFormat[8] = "%s : %d";

static int cur_7 = CF_EFFECT_FIRST;

static SchedulerState *handle_9 = 0;

char x1_senLexName[8] = "sen.lex";

char x1_senXtxName[8] = "sen.xtx";
