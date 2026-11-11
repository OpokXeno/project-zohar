#include "common.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/data.h"
#include "main/party.h"
#include "main/sef.h"
#include "main/srs.h"
#include "main/xgl_2.h"
#include "main/xgl_font.h"
#include "main/xgl_light.h"
#include "main/xgl_pad.h"
#include "main/xgl_sound.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "ov01/m_cam.h"
#include "nml_model_set.h"
#include "xgl_render.h"
#include "x1_vec.h"
#include "zohar/zmem.h"

/* The travel members of the studio camera are named in the camera code's own view of the
 * record (src/main/xgl_camera.h), which xgl_camera.c reads the studio cameras through. */
typedef struct XglCamera XglCamera;
typedef struct XglCameraScreen XglCameraScreen;
#include "xgl_camera.h"

/*
 * The effect viewer of the developers (SimajiriTest): a file browser, a mode menu and four
 * viewers that load and play the effects of the sef library on a dummy map. Nothing in the
 * game starts it. The original read its files from the development host
 * (host0:/home/xeno/work/, the srs library's host load mode). The port keeps the viewer
 * whole: the file list comes from the file layer (xglCdFileSelect) and the host load mode
 * of the srs library finds no files, so the viewers show their menus and the effects that
 * are already resident.
 */

#define SCAM_TAKE_DEFAULT_RATE 0.1f
#define SCAM_TAKE_DEFAULT_RANGE 2.6f

/* Effect viewer exit chord on XglPadRecord.button_state: SELECT held (bit 8 of the held
 * halfword) while START is pressed (bit 11 of the pressed halfword). */
#define EFFECT_VIEWER_EXIT_CHORD 0x08000100

/* The work areas of the viewer. The original kept them at fixed addresses of the main
 * memory, one after the other. */
#define EFFECT_VIEWER_FILE_LIST_SIZE 0x160000
#define EFFECT_VIEWER_GRIDLEX_SIZE 0x7200
#define EFFECT_VIEWER_GRIDXTX_SIZE 0x1500
#define EFFECT_VIEWER_HAMALEX_SIZE 0x2300
#define EFFECT_VIEWER_HAMAXTX_SIZE 0x8500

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

/* The battle map of the dummy map. */
#define EFFECT_VIEWER_MAP 10

/* Menu entries returned by debugEffectConfig, in menu_3 order (the
 * ColliTest*Label strings). */
enum EffectViewerMode {
    EFFECT_VIEWER_BATTLE = 0,       /* ColliTestBattleLabel */
    EFFECT_VIEWER_BATTLE_DEBUG = 1, /* ColliTestBattleDebugLabel */
    EFFECT_VIEWER_CF_DEBUG = 2,     /* ColliTestCfDebugLabel */
    EFFECT_VIEWER_DEBUG = 3,        /* ColliTestDebugLabel */
    EFFECT_VIEWER_TITLE = 4         /* ColliTestTitleLabel */
};

/*
 * The state of the file selector of the file layer. The record is xgl_cd.c's CdFileSelect,
 * which that file keeps to itself. It is repeated here member for member: x1_xglCdFileSelect
 * fills `path` with the chosen entry's path.
 */
typedef struct CdFileSelect {
    int x;
    int y;
    int rows;
    int state;
    char directory[0x100];
    char *list;
    unsigned int list_size;
    void (*print)(int x, int y, const char *format, ...);
    char path[0x100];
    unsigned short entry_count;
    short first_row;
    short x1_cursor;
    int list_index;
    char *list_position;
} CdFileSelect;

extern s16 x1__sdrawFloor;
extern const char x1_nowLoadingText[];
extern const char x1_pressConfirmToStartText[];
extern const char x1_enemyZSelectFormat[];
extern const char x1_comboEnemyEffectSelectText[];
extern char x1_pauseText[];
extern char x1_enemySelectFormat[];
extern char x1_senLexName[];
extern char x1_senXtxName[];
extern XglPadRecord x1_PadData[2];
extern const char x1_cfEffectSelectText[];
extern const char x1_hamaLexName[];
extern const char x1_hamaXtxName[];
extern Matrix4 x1__defMatLcMod[];
extern Matrix4 x1__defMatLn[];
extern const char x1_debugVersionFormat[16];
extern const char x1_buildDateText[16];
extern const char x1_buildTimeText[16];
extern const char x1_setPathDebugCursorText[];
extern const char x1_debugDbSelectFormat[];
extern const char x1_effectSelectionText[];
extern const char x1_setPathLoadingText[];

extern char x1_ColliTestTitleLabel[16];
extern char x1_ColliTestBattleLabel[16];
extern char x1_ColliTestCfDebugLabel[16];
extern char x1_ColliTestBattleDebugLabel[24];
extern char x1_ColliTestDebugLabel[16];

/* The sef library's battle side and the battle overlay, declared with the types of the
 * files that define them. */
extern void x1_sefLoadEffect(int effect_no, int character_id);
extern void x1_sefCreateEffect(SefEffectRequest *request);
extern int x1_sefCheckLoad(void);
extern void x1_sefInitEffectBattle(void);
extern void x1_sefSetupPlayer(int character_id, int weapon_id, int setup_value_2, int setup_value_3);
extern void x1_sefSetupEnemy(int character_id);
extern void x1_sefHitEffect(void);
extern short x1_srsEftNo2WeaponID(int effectNo);
extern int x1_xglCdFileSelect(CdFileSelect *select);
extern StudioLight *x1_xglStudioGetLight2(void);
extern void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);
extern void x1_MBattleExec(void);
extern void x1_debugBattleConfig(void);
extern void x1_battleProc(void);
extern void x1_dataMapLoad(int mapNo);
extern void x1_mapInit(void);
extern int x1_dataCdSync(void);
extern void x1_mapDisp(int mapNo);
extern void x1_entryFirstInit(void);

void x1_srsSetViewPath(char *path);
void x1_initFileSelect(void);
int x1_execFileSelect(void);
void x1_setPath(char *filename);
void x1_SinitCamera(void);
void x1_sdbDebugCamera(void);
void x1_SimajiriTest(void);

static void dummyMapLoad(void);
static void splitName(char *filename, char *path, char *name);
static void seffectDebugBattle(void);
static void seffectDebugCf(void);
static void seffectDebugDb(void);
static void dummyMapDraw(void);
static int debugEnemySelect(void);

static char basepath[23] = "host0:/home/xeno/work/";

static int cur_6 = 1;

static SchedulerState *handle_9 = 0;

static Vector4 point_10 = {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 0.0f};

static Vector4 angle_11 = {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 0.0f};

/* The work areas of the viewer, allocated once by initFileSelect. */
static ZmemScope *viewerScope;
static char *fileListArea = 0;
static char *filelist = 0; /* the file list of the selector, null until the selector is set up */
static char *gridlexTop = 0;
static char *gridxtxTop = 0;
static char *hamalexTop = 0;
static char *hamaxtxTop = 0;

static s16 loaded = 0;
static s16 mapdisp = 1;
static s16 casdisp = 0;
static s16 tgtdisp = 0;

s16 x1__debugPause = 0;

static int cur_7 = CF_EFFECT_FIRST;

static Vector4 pos_14 = {0.0f, 0.0f, 0.0f, 1.0f};

static Vector4 caspos_15 = {0.0f, 0.0f, 0.0f, 1.0f};

static Vector4 tgtpos_16 = {0.0f, 0.0f, -4.0f, 1.0f};

static Vector4 scale_17 = {0.1f, 0.1f, 0.1f, 1.0f};

static int cur_2 = 0;

static int menumax_4 = 5;

static char *menu_3[5] = {x1_ColliTestBattleLabel, x1_ColliTestBattleDebugLabel, x1_ColliTestCfDebugLabel,
                          x1_ColliTestDebugLabel, x1_ColliTestTitleLabel};

static int sftMode = 0;

static int cur_5 = 1;

static char path_0[0x80];

static char name_1[0x40];

static SefEffectRequest prm_8;

/* The dummy actor of the CF viewer, set up at unit scale. Nothing reads it. */
static Actor dmyActor_12;

static SefEffectRequest prm_13;

static CdFileSelect cfs;

/* The pad of the first controller. */
static const XglPadRecord *viewerPad(void) {
    return &x1_PadData[0];
}

/* Whether SELECT is held while START is pressed. */
static int exitChord(void) {
    return (viewerPad()->button_state & EFFECT_VIEWER_EXIT_CHORD) == EFFECT_VIEWER_EXIT_CHORD;
}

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
    const char *slash = strrchr(filename, '/');
    size_t nameLength = strlen(slash != 0 ? slash + 1 : filename);

    /* The original had no limit: a path longer than the two buffers overran them. */
    if (strlen(filename) >= sizeof(path_0) || nameLength >= sizeof(name_1)) {
        return;
    }
    splitName(filename, path_0, name_1);
    x1_srsSetViewPath(path_0);
}

/* Sets up the file selector state and the work areas of the viewer. Does nothing once the file list is set. */
void x1_initFileSelect(void) {
    CdFileSelect *selector = &cfs;

    if (filelist != 0)
        return;
    if (viewerScope == 0) {
        viewerScope = zmem_scope_open(ZMEM_SESSION, "effect viewer");
        gridlexTop = zmem_alloc(viewerScope, EFFECT_VIEWER_GRIDLEX_SIZE, 64, "effect viewer grid model");
        gridxtxTop = zmem_alloc(viewerScope, EFFECT_VIEWER_GRIDXTX_SIZE, 64, "effect viewer grid textures");
        hamalexTop = zmem_alloc(viewerScope, EFFECT_VIEWER_HAMALEX_SIZE, 64, "effect viewer marker model");
        hamaxtxTop = zmem_alloc(viewerScope, EFFECT_VIEWER_HAMAXTX_SIZE, 64, "effect viewer marker textures");
        fileListArea = zmem_alloc(viewerScope, EFFECT_VIEWER_FILE_LIST_SIZE, 64, "effect viewer file list");
    }
    if (fileListArea == 0) {
        return;
    }
    filelist = fileListArea;
    selector->y = EFFECT_VIEWER_FILE_TOP;
    selector->state = 0;
    selector->x = EFFECT_VIEWER_FILE_LEFT;
    selector->rows = EFFECT_VIEWER_FILE_ROWS;
    strcpy(selector->directory, basepath);
    selector->list = filelist;
    selector->list_size = EFFECT_VIEWER_FILE_LIST_SIZE;
    selector->print = x1_xglFontDebugPrintf;
}

/* Runs the file selector until a file is chosen. Stores the path with setPath and returns 1 or 2. */
int x1_execFileSelect(void) {
    int result;

    for (;;) {
        x1_xglRenderClearFrame();
        result = x1_xglCdFileSelect(&cfs);
        switch (result) {
        case 0: break;
        case 1: x1_setPath(cfs.path); return 1;
        case 2: x1_setPath(cfs.path); return 2;
        }
        x1_xglSleep();
    }
}

/* Runs one effect frame. START toggles the debug pause. While paused, the effect runs only with SELECT held. */
static void sdbExecEffect(void) {
    const XglPadRecord *pad = viewerPad();
    u16 toggled;
    u16 debugPaused;

    if (pad->pressed & PAD_START) {
        toggled = (x1__debugPause == 0);
        x1__debugPause = toggled;
        debugPaused = toggled;
    } else {
        debugPaused = x1__debugPause;
    }

    if (debugPaused == 0 || (pad->repeated & PAD_SELECT)) {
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
    int i;

    for (i = 0; i < count; i++) {
        x1_xglFontDebugPrintf(x + 8, y + i * dy, list[i]);
    }
}

/* Shows the debug mode menu. Returns the chosen index, or -1 when the exit chord is pressed. */
static int debugEffectConfig(void) {
    char versionText[0x100];
    int lineSpacing = 0x10;
    int pressed;

    while (1) {
        x1_xglRenderClearFrame();
        sprintf(versionText, x1_debugVersionFormat, x1_buildDateText, x1_buildTimeText);
        x1_xglFontDebugPrintf(0x10, 0x10, versionText);
        x1_xglFontDebugPrintf(0x10, cur_2 * lineSpacing + 0x1c, x1_setPathDebugCursorText);
        sdebufPrintMenu(0x10, 0x10, 0x10, menu_3, menumax_4);

        if (exitChord()) {
            cur_2 = -1;
            break;
        }

        pressed = viewerPad()->pressed;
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

/* Moves an effect number by the shoulder buttons and LEFT/RIGHT. */
static int stepSelection(int value) {
    u16 repeat = viewerPad()->repeated;

    if (repeat & PAD_L1)
        value -= EFFECT_SELECT_STEP_MEDIUM;
    if (repeat & PAD_L2)
        value -= EFFECT_SELECT_STEP_COARSE;
    if (repeat & PAD_LEFT)
        value--;
    if (repeat & PAD_R2)
        value += EFFECT_SELECT_STEP_COARSE;
    if (repeat & PAD_R1)
        value += EFFECT_SELECT_STEP_MEDIUM;
    if (repeat & PAD_RIGHT)
        value++;
    return value;
}

/* Shows the db effect selector. Returns the chosen number (1..30), or -1 on exit. */
static int debugEffectSelect(void) {
    char text[0x100];

    while (1) {
        x1_xglRenderClearFrame();
        sprintf(text, x1_debugDbSelectFormat, cur_5 / 10, cur_5 % 10, cur_5);
        x1_xglFontDebugPrintf(0x10, 0x10, x1_effectSelectionText);
        x1_xglFontDebugPrintf(0x10, 0x20, text);
        if (exitChord()) {
            cur_5 = -1;
            break;
        }
        cur_5 = stepSelection(cur_5);
        if (cur_5 < DB_EFFECT_MIN)
            cur_5 = DB_EFFECT_MAX;
        if (cur_5 >= DB_EFFECT_MAX + 1)
            cur_5 = DB_EFFECT_MIN;
        if (viewerPad()->pressed & PAD_CIRCLE)
            break;
        x1_xglSleep();
    }
    x1_xglSleep();
    x1_xglRenderClearFrame();
    return cur_5;
}

/* The name of an effect for the selectors, empty for an effect without one. */
static const char *esdName(int effect) {
    const char *esd = x1_srsGetEsdData2(effect);

    return esd != 0 ? esd : "";
}

/* Shows the combo and enemy effect selector. Returns the chosen number, or -1 on exit. */
static int debugEnemySelect(void) {
    char text[0x100];
    char *esd;
    int previous;

    while (1) {
        x1_xglRenderClearFrame();
        if ((unsigned int)(cur_6 - 2900) < 99) {
            esd = x1_srsGetEsdData2(cur_6 - 100);
            if (esd != 0 && *esd != 0) {
                sprintf(text, x1_enemyZSelectFormat, esd, cur_6);
            } else {
                sprintf(text, x1_enemySelectFormat, esdName(cur_6 - 100), cur_6);
            }
        } else {
            sprintf(text, x1_enemySelectFormat, esdName(cur_6), cur_6);
        }
        x1_xglFontDebugPrintf(0x10, 0x10, x1_comboEnemyEffectSelectText);
        x1_xglFontDebugPrintf(0x10, 0x20, text);
        if (exitChord()) {
            cur_6 = -1;
            break;
        }
        previous = cur_6;
        cur_6 = stepSelection(cur_6);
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
        if (viewerPad()->pressed & PAD_CIRCLE)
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

    for (;;) {
        x1_xglRenderClearFrame();
        sprintf(text, x1_enemySelectFormat, esdName(cur_7), cur_7);
        x1_xglFontDebugPrintf(0x10, 0x10, x1_cfEffectSelectText);
        x1_xglFontDebugPrintf(0x10, 0x20, text);
        if (exitChord()) {
            cur_7 = -1;
            break;
        }
        cur_7 = stepSelection(cur_7);
        if (cur_7 < CF_EFFECT_FIRST)
            cur_7 = CF_EFFECT_END - 1;
        if (cur_7 >= CF_EFFECT_END)
            cur_7 = CF_EFFECT_FIRST;
        if (viewerPad()->pressed & PAD_CIRCLE)
            break;
        x1_xglSleep();
    }
    x1_xglSleep();
    x1_xglRenderClearFrame();
    return cur_7;
}

/* Takes the battle camera and gives it a fixed position, target and angle of view. */
static void SCamTake(void) {
    MCamPointParams params;

    X1_OVERLAY_CALL(1, x1_MCamTakeControl)();
    memset(&params, 0, sizeof(params));
    params.mode = MCAM_BASE_FIXED;
    params.fixedCoord.x = SCAM_TAKE_DEFAULT_RATE;
    params.fixedCoord.y = SCAM_TAKE_DEFAULT_RANGE;
    params.fixedCoord.z = 5.0f;
    params.fixedCoord.w = 1.0f;
    X1_OVERLAY_CALL(1, x1_MCamSet)(MCAM_POINT_COORD, &params);

    params.fixedCoord.x = 0.0f;
    params.fixedCoord.y = 2.0f;
    params.fixedCoord.z = 0.0f;
    params.fixedCoord.w = 1.0f;
    X1_OVERLAY_CALL(1, x1_MCamSet)(MCAM_POINT_TARGET, &params);

    params.perspectiveAngle = 40.0f;
    X1_OVERLAY_CALL(1, x1_MCamSet)(MCAM_POINT_PERS, &params);

    X1_OVERLAY_CALL(1, x1_MCamStoreParams)();
}

/* Resets the studio camera's position, chase yaw and distance and chase position, and the default studio light. */
void x1_SinitCamera(void) {
    StudioCamera *camera;
    CameraTravel *view;
    StudioLight *light;
    float focus = 1.4898003f;
    float lookHeight = 9.9308424f;

    x1_xglStudioChange(0);
    x1_xglStudioGetCamera(&camera, 0);
    view = &((XglCamera *)camera)->travel;
    view->chase_position.y = 1.0f;
    view->chase_position.z = 0.0f;
    view->position.z = 4.87f;
    view->chase_position.w = 1.0f;
    view->chase_yaw = focus;
    view->chase_distance = lookHeight;
    view->position.w = 1.0f;
    view->position.x = 0.435f;
    view->position.y = 2.0f;
    view->chase_position.x = 0.0f;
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
    prm_8.source = 0;
    prm_8.target = 0;
    prm_8.effect_no = effect;

    while (!exitChord()) {
        x1_xglRenderClearFrame();
        if (x1_sefCheckLoad() == 0) {
            x1_xglFontDebugPrintf(8, 8, x1_pressConfirmToStartText);
            if (viewerPad()->pressed & PAD_CIRCLE) {
                x1_sefCreateEffect(&prm_8);
            }
            x1__sdrawFloor = 1;
            if (viewerPad()->pressed & PAD_L1) {
                casdisp = (casdisp == 0);
            }
            if (viewerPad()->pressed & PAD_L2) {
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
    x1_vec_store(&dmyActor_12.scale, x1_vec_origin());
    dmyActor_12.scale.x = 1.0f;
    dmyActor_12.scale.w = 1.0f;
    dmyActor_12.scale.z = 1.0f;
    dmyActor_12.scale.y = 1.0f;
    dmyActor_12.rotation.w = 1.0f;
    dmyActor_12.inUseId = 1;
    x1_xglSleep();
    x1_xglRenderClearFrame();
    x1_sefInitEffectCf();
    dummyMapLoad();
    /* The original passed the address of its CF script area as the CF id, which the srs
     * library does not use. */
    x1_sefLoadEffectCf(0, effect);

    /* Frame loop: CIRCLE starts the effect, SQUARE kills it, the other buttons toggle the displays. */
    while (!exitChord()) {
        const XglPadRecord *pad = viewerPad();

        x1_xglRenderClearFrame();
        if (x1_sefCheckLoad() == 0) {
            x1_xglFontDebugPrintf(8, 8, x1_pressConfirmToStartText);
            if (pad->pressed & PAD_CIRCLE) {
                handle_9 = x1_sefCreateEffectCf(effect, &point_10, &angle_11);
            }
            if (pad->pressed & PAD_SQUARE) {
                x1_sefKillEffect(effect);
            }
            if (pad->pressed & PAD_R1) {
                mapdisp = (mapdisp == 0);
            }
            if (pad->repeated & PAD_R2) {
                if (handle_9 != 0) {
                    handle_9->display = (handle_9->display == 0);
                }
            }
            if (pad->pressed & PAD_L1) {
                casdisp = (casdisp == 0);
            }
            if (pad->pressed & PAD_L2) {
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
    int charNo;
    int effectType;
    int weapon;

    charNo = 0;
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
    x1_srsAnalyzeEftNo(effect, &charNo, &effectType);
    /* Set up the player or enemy model for the selected kind, then wait for loading. */
    if (charNo > 0) {
        weapon = 0;
        if ((unsigned int)(effect - EFFECT_WEAPON_BASE) < EFFECT_WEAPON_COUNT) {
            weapon = x1_srsEftNo2WeaponID(effect);
            charNo = 17;
        }
        if ((unsigned int)(charNo - 1) < PLAYER_CHARA_COUNT) {
            x1_sefSetupPlayer(charNo, weapon, 0, 0);
        } else if (charNo > PLAYER_CHARA_COUNT) {
            x1_sefSetupEnemy(charNo);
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
    prm_13.source = 0;
    prm_13.character_id = (u16)charNo;
    prm_13.target = 0;
    prm_13.effect_no = effect;
    prm_13.parent = 0;
    prm_13.special = 1;
    if ((u16)(effect - 2027) < 3) {
        prm_13.character_id = 2;
    }
    if ((u16)(prm_13.effect_no - 2040) < 2) {
        prm_13.character_id = 1;
    }
    x1_sefLoadEffect(effect, prm_13.character_id);

    /* Frame loop: CIRCLE creates the effect and CROSS runs the hit effect. */
    while (!exitChord()) {
        const XglPadRecord *pad = viewerPad();

        if (pad->pressed & PAD_R1) {
            mapdisp = (mapdisp == 0);
        }
        if (pad->pressed & PAD_L1) {
            casdisp = (casdisp == 0);
        }
        if (pad->pressed & PAD_L2) {
            tgtdisp = (tgtdisp == 0);
        }
        if (pad->pressed & PAD_TRIANGLE) {
            SCamTake();
        }
        if (pad->pressed & PAD_SQUARE) {
            X1_OVERLAY_CALL(1, x1_MCamReleaseControl)();
        }
        x1_xglRenderClearFrame();
        x1__sdrawFloor = 1;
        if (x1_sefCheckLoad() == 0) {
            x1_xglFontDebugPrintf(8, 8, x1_pressConfirmToStartText);
            if (pad->pressed & PAD_CIRCLE) {
                x1_sefCreateEffect(&prm_13);
            }
            if (pad->pressed & PAD_CROSS) {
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

/* Loads the dummy map resources once. The original passed the map number to mapInit,
 * which takes no argument. */
static void dummyMapLoad(void) {
    if (loaded == 0) {
        X1_OVERLAY_CALL(1, x1_mapInit)();
        X1_OVERLAY_CALL(1, x1_dataMapLoad)(EFFECT_VIEWER_MAP);
        x1_srsFileLoad(gridlexTop, x1_senLexName, 1);
        x1_srsFileLoad(gridxtxTop, x1_senXtxName, 1);
        x1_srsFileLoad(hamalexTop, x1_hamaLexName, 1);
        x1_srsFileLoad(hamaxtxTop, x1_hamaXtxName, 1);
        loaded = 1;
    }
}

/* Draws one of the viewer's models at position, scaled by scale_17. */
static void drawViewerModel(const Vector4 *position, char *model, char *texture, int lit) {
    Matrix4 place;

    if (model == 0 || texture == 0) {
        return;
    }
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackTrans(&position->x);
    x1_xglMatrixStackScale(&scale_17.x);
    x1_xglMatrixStackSave(place);
    x1_nmlModelSetTexture(texture);
    x1_nmlModelSetPlace(&place);
    if (lit) {
        x1_nmlModelSetLight(x1__defMatLcMod, x1__defMatLn);
    }
    x1_nmlModelEntry((NmlModel *)model);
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
        X1_OVERLAY_CALL(1, x1_mapDisp)(EFFECT_VIEWER_MAP);
        drawViewerModel(&pos_14, gridlexTop, gridxtxTop, 1);
    }
    if (casdisp != 0) {
        drawViewerModel(&caspos_15, hamalexTop, hamaxtxTop, 1);
    }
    if (tgtdisp != 0) {
        drawViewerModel(&tgtpos_16, hamalexTop, hamaxtxTop, 0);
    }
}

/* Effect viewer entry point. Runs the file selector, mode menu and chosen viewer until the title mode is picked. */
void x1_SimajiriTest(void) {
    x1__debugPause = 0;
    filelist = 0;
    loaded = 0;
    x1_xglRenderClearFrame();
    x1_ClearEnv.value.color_r = 0;
    x1_ClearEnv.value.color_g = 4;
    x1_ClearEnv.value.color_b = 12;
    x1_ClearEnv.value.color_a = 0;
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


s16 x1__sdrawFloor = 0;

char x1_pauseText[8] = "PAUSE";

const char x1_setPathDebugCursorText[4] = ">";

char x1_enemySelectFormat[8] = "%s : %d";

char x1_senLexName[8] = "sen.lex";

char x1_senXtxName[8] = "sen.xtx";
